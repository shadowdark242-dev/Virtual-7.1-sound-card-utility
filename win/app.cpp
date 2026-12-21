#include "diagnostics.hpp"
#include "engine.hpp"
#include "page.hpp"
#include <WebView2.h>
#include <algorithm>
#include <fstream>
#include <json.hpp>
#include <set>
#include <shellapi.h>
#include <shlobj.h>
#include <sstream>
#include <windows.h>
#include <wrl/client.h>
#ifdef __MINGW32__
__CRT_UUID_DECL(ICoreWebView2NavigationStartingEventHandler, 0x9adbe429, 0xf36d,
                0x432b, 0x9d, 0xdc, 0xf8, 0x88, 0x1f, 0xbd, 0x76, 0xe3)
__CRT_UUID_DECL(ICoreWebView2WebMessageReceivedEventHandler, 0x57213f19, 0x00e6,
                0x49fa, 0x8e, 0x07, 0x89, 0x8e, 0xa0, 0x1e, 0xcb, 0xd2)
__CRT_UUID_DECL(ICoreWebView2CreateCoreWebView2ControllerCompletedHandler,
                0x6c4819f3, 0xc9b7, 0x4260, 0x81, 0x27, 0xc9, 0xf5, 0xbd, 0xe7,
                0xf6, 0x8c)
__CRT_UUID_DECL(ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler,
                0x4e8a3389, 0xc9d8, 0x4bd2, 0xb6, 0xb5, 0x12, 0x4f, 0xee, 0x6c,
                0xc1, 0x4d)
#endif

using Microsoft::WRL::ComPtr;
using Json = nlohmann::json;
namespace fs = std::filesystem;
using namespace desktop;
namespace {
HWND window;
ComPtr<ICoreWebView2Controller> controller;
ComPtr<ICoreWebView2> view;
Engine playback, microphone;
Diagnostics diagnostics;
fs::path home, exe, folder;
std::set<std::string> profiles;
NOTIFYICONDATAW tray{};
HANDLE setup = nullptr;
HANDLE audioRestartProcess = nullptr;
bool audioRestarting = false;
ULONGLONG audioResumeAt = 0, audioResumeDeadline = 0;
DWORD audioRestartExit = 1;
std::string audioError;
std::wstring initialPage;
Json saved;
bool dirty = false, ready = false, smoke = false;
std::wstring systemOutput;
void trace(const std::string &line) {
  if (smoke)
    std::ofstream(home / L"launch.log", std::ios::app) << line << '\n';
}
UINT_PTR saveTimer = 2;
std::string utf(std::wstring_view s) {
  int count = WideCharToMultiByte(CP_UTF8, 0, s.data(), int(s.size()), nullptr,
                                  0, nullptr, nullptr);
  std::string out(count, 0);
  if (count)
    WideCharToMultiByte(CP_UTF8, 0, s.data(), int(s.size()), out.data(), count,
                        nullptr, nullptr);
  return out;
}
std::wstring wide(std::string_view s) {
  int count =
      MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), nullptr, 0);
  std::wstring out(count, 0);
  if (count)
    MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), out.data(), count);
  return out;
}
void post(const Json &data) {
  if (data.value("op", "") == "error")
    diagnostics.write("ERROR " + data.value("message", ""));
  if (view)
    view->PostWebMessageAsJson(wide(data.dump()).c_str());
}
void issue(const std::string &msg) {
  diagnostics.write(msg);
  if (ready)
    post({{"op", "diagnostic"}, {"message", msg}});
}
struct Monitor {
  long error = 0;
  int drops = 0, channels = 0;
  ULONGLONG lastReport = 0, startedAt = 0;
  // Discontinuities right after a stream (re)starts are expected while the
  // queues fill; they are logged as INFO instead of warnings.
  static constexpr ULONGLONG startupWindow = 2000;
  void poll(const std::string &label, Engine &e) {
    auto code = e.error.load();
    if (code != error && code) {
      std::ostringstream reason;
      reason << "ERROR " << label << " " << e.phase.load() << " HRESULT=0x"
             << std::hex << DWORD(code);
      if (code == HRESULT(0x88890004))
        reason << " device invalidated; refresh devices";
      if (code == HRESULT(0x88890008))
        reason << " unsupported format";
      if (code == E_ACCESSDENIED)
        reason << " access denied; check audio permissions";
      issue(reason.str());
    }
    error = code;
    if (channels != e.channels.load()) {
      channels = e.channels.load();
      startedAt = channels ? GetTickCount64() : 0;
      diagnostics.write(
          "INFO " + label +
          (channels ? " started " + std::to_string(channels) + "ch at 48000 Hz"
                    : " stopped"));
    }
    if (drops > e.drops)
      drops = 0;
    auto now = GetTickCount64();
    if ((!lastReport || now - lastReport >= 5000) &&
        (drops < e.drops || e.cpu > 750)) {
      int count = e.drops.load();
      const bool startup = startedAt && now - startedAt < startupWindow;
      std::string line = (startup ? "INFO " : "WARN ") + label +
                         (startup ? " startup" : "") + " discontinuities +" +
            std::to_string(count - drops) +
            " total capture gaps=" + std::to_string(e.gaps.load()) +
            " total queue overruns=" + std::to_string(e.overruns.load()) +
            " DSP=" + std::to_string(e.cpu / 10) +
            "% estimated queue=" + std::to_string(e.latency.load()) + "ms";
      if (startup)
        diagnostics.write(line);
      else
        issue(line);
      drops = count;
      lastReport = now;
    }
  }
};
Monitor playMonitor, micMonitor;
void save() {
  if (!dirty || smoke)
    return;
  std::ofstream file(home / L"settings.tmp", std::ios::binary);
  file << saved.dump(2);
  file.close();
  if (file &&
      MoveFileExW((home / L"settings.tmp").c_str(),
                  (home / L"settings.json").c_str(), MOVEFILE_REPLACE_EXISTING))
    dirty = false;
  else
    post({{"op", "error"}, {"message", "Failed to save settings."}});
}
constexpr auto runKey = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
bool startup() {
  wchar_t buffer[2048]{};
  DWORD bytes = sizeof buffer;
  return RegGetValueW(HKEY_CURRENT_USER, runKey, L"Virtual71", RRF_RT_REG_SZ,
                      nullptr, buffer, &bytes) == ERROR_SUCCESS;
}
void startup(bool enabled) {
  if (smoke)
    return;
  auto cmd = L"\"" + exe.wstring() + L"\" --tray";
  auto result =
      enabled ? RegSetKeyValueW(HKEY_CURRENT_USER, runKey, L"Virtual71", REG_SZ,
                                cmd.c_str(),
                                DWORD((cmd.size() + 1) * sizeof(wchar_t)))
              : RegDeleteKeyValueW(HKEY_CURRENT_USER, runKey, L"Virtual71");
  if (result != ERROR_SUCCESS)
    post(
        {{"op", "error"}, {"message", "Windows startup registration failed."}});
}
Json endpoints(bool input) {
  Json list = Json::array();
  for (auto &ep : devices(input)) {
    auto name = utf(ep.name) + " · " + std::to_string(ep.channels) + " ch / " +
                std::to_string(ep.bits) + " bit / " + std::to_string(ep.hz) +
                " Hz";
    list.push_back(
        {{"name", name}, {"id", utf(ep.id)}, {"channels", ep.channels}});
  }
  return list;
}
void scan(bool initial) {
  systemOutput = defaultOutput();
  profiles.clear();
  std::error_code ec;
  fs::recursive_directory_iterator it(
      folder, fs::directory_options::skip_permission_denied, ec);
  for (; !ec && it != fs::recursive_directory_iterator{} &&
         profiles.size() < 5000;
       it.increment(ec)) {
    if (it.depth() >= 3)
      it.disable_recursion_pending();
    if (it->is_regular_file(ec) &&
        !_wcsicmp(it->path().extension().c_str(), L".wav"))
      profiles.insert(utf(it->path().lexically_relative(folder).wstring()));
  }
  if (ec)
    issue("WARN HRIR folder scan failed: " + std::to_string(ec.value()));
  diagnostics.write("INFO Profile scan: " + std::to_string(profiles.size()) +
                    " WAV files");
  Json data = {{"op", "devices"},
               {"inputs", endpoints(true)},
               {"outputs", endpoints(false)},
               {"folder", utf(folder.wstring())},
               {"profiles", profiles},
               {"startup", startup()},
               {"defaultOutput", utf(systemOutput)}};
  if (initial)
    data["state"] = saved;
  post(data);
}
void browse() {
  ComPtr<IFileOpenDialog> dialog;
  if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr,
                              CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dialog))))
    return;
  dialog->SetOptions(FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM | FOS_PATHMUSTEXIST);
  ComPtr<IShellItem> item;
  PWSTR path = nullptr;
  if (SUCCEEDED(dialog->Show(window)) && SUCCEEDED(dialog->GetResult(&item)) &&
      SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &path))) {
    folder = path;
    CoTaskMemFree(path);
    scan(false);
  }
}
void configure(Engine &engine, const Json &j, bool mic) {
  if (!j.at("enabled").get<bool>() || smoke) {
    engine.stop();
    return;
  }
  Route r{wide(j.at("src").get<std::string>()),
          wide(j.at("dst").get<std::string>()),
          {},
          mic,
          {}};
  if (!mic && r.output == L"@default")
    r.output = defaultOutput();
  if (r.input.empty() || r.output.empty() || r.input == L"loop:" + r.output) {
    engine.stop();
    audioError = mic ? "Select mic input and output"
                     : "Select distinct playback devices";
    return;
  }
  v71::Controls c;
  j.at("eq").get_to(c.eq);
  c.threshold = j.at("threshold");
  if (mic) {
    c.gain[8] = j.at("gain");
    c.suppression = j.at("suppression");
    c.transient = j.at("transient");
    c.gate = j.at("gate");
    c.release = j.at("release");
    c.routing = j.at("routing");
    c.ratio = j.at("ratio");
  } else {
    r.testSample = folder.parent_path() / L"test_surround.ogg";
    auto name = j.at("profile").get<std::string>();
    if (!name.empty()) {
      if (!profiles.contains(name)) {
        engine.stop();
        audioError = "Rescan profile folder";
        return;
      }
      r.profile = folder / wide(name);
    }
    j.at("gains").get_to(c.gain);
    j.at("pan").get_to(c.pan);
    j.at("distance").get_to(c.distance);
    c.format = j.at("format");
    c.surround = j.at("surround");
    c.match = j.at("match");
    c.limit = j.at("limit");
    c.upmix = j.at("upmix");
    c.bass = j.at("bass");
    c.clarity = j.at("clarity");
    c.test = j.at("test");
  }
  try {
    engine.update(r, c);
  } catch (...) {
    audioError = "Could not switch HRIR. Previous profile retained.";
    post({{"op", "error"}, {"message", audioError}});
  }
}
Json stats(Engine &engine) {
  Json peaks = Json::array();
  for (auto &v : engine.peaks)
    peaks.push_back(v.load());
  std::ostringstream error;
  if (engine.error)
    error << "0x" << std::hex << DWORD(engine.error.load());
  return {{"n", engine.channels.load()},
          {"cpu", engine.cpu.load()},
          {"ms", engine.latency.load()},
          {"drops", engine.drops.load()},
          {"peaks", peaks},
          {"testState", engine.testState.load()},
          {"sampleAvailable", engine.sampleAvailable.load()},
          {"detected", engine.detected.load()},
          {"error", error.str()}};
}
void install() {
  if (audioRestarting) {
    post({{"op", "install"},
          {"busy", false},
          {"message", "Wait for Windows Audio to restart."}});
    return;
  }
  if (setup || smoke)
    return;
  if (MessageBoxW(
          window,
          L"Download VB-Cable from VB-Audio and run the verified installer? "
          L"Confirm the Windows elevation prompt to continue.",
          L"Virtual 7.1", MB_YESNO | MB_ICONQUESTION) != IDYES) {
    post({{"op", "install"}, {"busy", false}, {"message", "Cancelled."}});
    return;
  }
  wchar_t system[MAX_PATH]{};
  GetSystemDirectoryW(system, MAX_PATH);
  auto shell = fs::path(system) / L"WindowsPowerShell\\v1.0\\powershell.exe";
  auto args = L"-NoProfile -File \"" +
              (exe.parent_path() / L"InstallCable.ps1").wstring() + L"\"";
  SHELLEXECUTEINFOW info{};
  info.cbSize = sizeof info;
  info.fMask = SEE_MASK_NOCLOSEPROCESS;
  info.hwnd = window;
  info.lpFile = shell.c_str();
  info.lpParameters = args.c_str();
  info.nShow = SW_SHOWNORMAL;
  if (ShellExecuteExW(&info))
    setup = info.hProcess;
  post({{"op", "install"},
        {"busy", bool(setup)},
        {"message", setup ? "Downloading and verifying setup…"
                          : "Could not launch PowerShell."}});
}
void resumeAfterAudioRestart() {
  audioRestarting = false;
  audioResumeAt = 0;
  std::string message = audioRestartExit == 0
                            ? "Windows Audio restarted. Devices refreshed."
                            : "Windows Audio restart failed or was cancelled.";
  try {
    scan(false);
  } catch (...) {
    message += " Use Refresh to reconnect devices.";
    issue("ERROR Failed to refresh after Windows Audio restart");
  }
  diagnostics.write(std::string(audioRestartExit == 0 ? "INFO " : "WARN ") +
                    message);
  post({{"op", "restartAudio"}, {"busy", false}, {"message", message}});
}
void restartAudio() {
  if (audioRestarting)
    return;
  if (smoke || setup) {
    post({{"op", "restartAudio"},
          {"busy", false},
          {"message", "Windows Audio restart is unavailable right now."}});
    return;
  }
  audioRestarting = true;
  audioRestartExit = 1;
  playback.stop();
  microphone.stop();
  diagnostics.write("INFO Windows Audio restart requested");
  post({{"op", "restartAudio"},
        {"busy", true},
        {"message", "Waiting for administrator approval…"}});
  wchar_t system[MAX_PATH]{};
  GetSystemDirectoryW(system, MAX_PATH);
  const auto shell =
      fs::path(system) / L"WindowsPowerShell\\v1.0\\powershell.exe";
  // Only the fixed service operation runs with administrator permissions.
  constexpr auto args =
      L"-NoLogo -NoProfile -NonInteractive -Command \""
      L"try { Restart-Service -Name Audiosrv -Force -ErrorAction Stop; "
      L"(Get-Service -Name "
      L"Audiosrv).WaitForStatus('Running',[TimeSpan]::FromSeconds(15)); exit 0 "
      L"} "
      L"catch { try { Start-Service -Name Audiosrv -ErrorAction Stop } catch "
      L"{}; exit 1 }\"";
  SHELLEXECUTEINFOW info{};
  info.cbSize = sizeof info;
  info.fMask = SEE_MASK_NOCLOSEPROCESS;
  info.hwnd = window;
  info.lpVerb = L"runas";
  info.lpFile = shell.c_str();
  info.lpParameters = args;
  info.nShow = SW_HIDE;
  if (ShellExecuteExW(&info) && info.hProcess) {
    audioRestartProcess = info.hProcess;
    post({{"op", "restartAudio"},
          {"busy", true},
          {"message", "Restarting Windows Audio…"}});
  } else {
    diagnostics.write("WARN Windows Audio restart launch failed: " +
                      std::to_string(GetLastError()));
    resumeAfterAudioRestart();
  }
}
void receive(const Json &data) {
  auto op = data.at("op").get<std::string>();
  if (op != "configure")
    trace(op);
  if (op == "ready") {
    ready = true;
    scan(true);
  } else if (op == "logs")
    ShellExecuteW(window, L"open", (home / L"logs").c_str(), nullptr, nullptr,
                  SW_SHOW);
  else if (op == "diagnostic")
    diagnostics.write("ERROR WebView " +
                      data.value("message", "Unknown exception"));
  else if (op == "restartAudio")
    restartAudio();
  else if (audioRestarting &&
           (op == "scan" || op == "browse" || op == "format"))
    post({{"op", "restartAudio"},
          {"busy", true},
          {"message", "Wait for Windows Audio to restart."}});
  else if (op == "scan") {
    folder = wide(data.at("folder").get<std::string>());
    scan(false);
  } else if (op == "browse")
    browse();
  else if (op == "format" && !smoke) {
    if (playback.channels || microphone.channels) {
      post({{"op", "error"},
            {"message", "Turn the engine off before configuring VB-Cable."}});
      return;
    }
    if (MessageBoxW(window,
                    L"Set VB-Audio CABLE Input to 7.1, 24 bit, 48 kHz? This "
                    L"may interrupt other applications using the cable.",
                    L"Configure VB-Cable",
                    MB_YESNO | MB_ICONQUESTION) == IDYES) {
      HRESULT hr = configureCable();
      scan(false);
      if (FAILED(hr)) {
        issue("ERROR Cable configuration failed HRESULT=" + std::to_string(hr));
        post({{"op", "error"},
              {"message", "Use Windows Sound to configure CABLE Input "
                          "manually, then refresh."}});
      } else
        diagnostics.write("INFO Verified CABLE Input format 8ch 24bit 48000Hz");
    }
  } else if (op == "sound")
    ShellExecuteW(window, L"open", L"control.exe", L"mmsys.cpl", nullptr,
                  SW_SHOW);
  else if (op == "install")
    install();
  else if (op == "startup")
    startup(data.at("enabled").get<bool>());
  else if (op == "configure") {
    auto previous = audioError;
    diagnostics.enable(data.at("state").value("logging", true));
    audioError.clear();
    if (!audioRestarting) {
      configure(playback, data.at("play"), false);
      if (data.at("mic").at("enabled").get<bool>() &&
          data.at("play").at("src") ==
              "loop:" + data.at("mic").at("dst").get<std::string>()) {
        microphone.stop();
        audioError = "Choose a separate mic route";
      } else
        configure(microphone, data.at("mic"), true);
    }
    if (!audioError.empty() && previous != audioError)
      issue("WARN " + audioError);
    if (smoke)
      trace("configure");
    saved = data.at("state");
    dirty = true;
    SetTimer(window, saveTimer, 400, nullptr);
    if (smoke)
      PostMessageW(window, WM_CLOSE, 0, 0);
  }
}
// Process-lifetime callback objects, owned by the STA.
template <class T, class... Args> struct Callback final : T {
  using Fn = HRESULT (*)(Args...);
  Fn fn;
  explicit Callback(Fn f) : fn(f) {}
  HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id, void **out) override {
    if (!out)
      return E_POINTER;
    *out = nullptr;
    if (id != __uuidof(IUnknown) && id != __uuidof(T))
      return E_NOINTERFACE;
    *out = static_cast<T *>(this);
    AddRef();
    return S_OK;
  }
  ULONG STDMETHODCALLTYPE AddRef() override { return 2; }
  ULONG STDMETHODCALLTYPE Release() override { return 1; }
  HRESULT STDMETHODCALLTYPE Invoke(Args... args) override {
    try {
      return fn(args...);
    } catch (...) {
      return E_FAIL;
    }
  }
};
void resize() {
  if (controller) {
    RECT rect{};
    GetClientRect(window, &rect);
    controller->put_Bounds(rect);
  }
}
void fail() {
  diagnostics.write("ERROR WebView2 initialization failed");
  if (!smoke)
    MessageBoxW(window,
                L"Cannot load the interface. Check the Microsoft Edge WebView2 "
                L"Runtime.",
                L"Virtual 7.1", MB_ICONERROR);
  DestroyWindow(window);
}
Callback<ICoreWebView2WebMessageReceivedEventHandler, ICoreWebView2 *,
         ICoreWebView2WebMessageReceivedEventArgs *>
    message([](ICoreWebView2 *,
               ICoreWebView2WebMessageReceivedEventArgs *args) -> HRESULT {
      LPWSTR src = nullptr, raw = nullptr;
      if (FAILED(args->get_Source(&src)))
        return E_FAIL;
      bool local = wcscmp(src, L"about:blank") == 0 || initialPage == src;
      CoTaskMemFree(src);
      if (!local || FAILED(args->get_WebMessageAsJson(&raw)))
        return E_ACCESSDENIED;
      auto text = utf(raw);
      CoTaskMemFree(raw);
      try {
        receive(Json::parse(text));
      } catch (...) {
        trace("error");
        post({{"op", "error"},
              {"message", "Cannot apply settings. Refresh devices or check the "
                          "profile folder."}});
      }
      return S_OK;
    });
Callback<ICoreWebView2NavigationStartingEventHandler, ICoreWebView2 *,
         ICoreWebView2NavigationStartingEventArgs *>
    navigation([](ICoreWebView2 *,
                  ICoreWebView2NavigationStartingEventArgs *args) -> HRESULT {
      LPWSTR uri = nullptr;
      if (SUCCEEDED(args->get_Uri(&uri))) {
        if (initialPage.empty() &&
            std::wstring_view(uri).starts_with(L"data:text/html"))
          initialPage = uri;
        args->put_Cancel(initialPage != uri &&
                         wcscmp(uri, L"about:blank") != 0);
        CoTaskMemFree(uri);
      }
      return S_OK;
    });
Callback<ICoreWebView2CreateCoreWebView2ControllerCompletedHandler, HRESULT,
         ICoreWebView2Controller *>
    created([](HRESULT hr, ICoreWebView2Controller *ctrl) -> HRESULT {
      if (FAILED(hr) || !ctrl || FAILED(ctrl->get_CoreWebView2(&view))) {
        fail();
        return E_FAIL;
      }
      controller = ctrl;
      resize();
      ComPtr<ICoreWebView2Settings> settings;
      if (SUCCEEDED(view->get_Settings(&settings))) {
        settings->put_AreDefaultContextMenusEnabled(FALSE);
        settings->put_AreDevToolsEnabled(FALSE);
        settings->put_IsZoomControlEnabled(FALSE);
      }
      EventRegistrationToken token{};
      view->add_WebMessageReceived(&message, &token);
      view->add_NavigationStarting(&navigation, &token);
      trace("navigate");
      return view->NavigateToString(wide(page).c_str());
    });
Callback<ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler, HRESULT,
         ICoreWebView2Environment *>
    environment([](HRESULT hr, ICoreWebView2Environment *env) -> HRESULT {
      if (FAILED(hr) || !env ||
          FAILED(env->CreateCoreWebView2Controller(window, &created))) {
        fail();
        return E_FAIL;
      }
      return S_OK;
    });

LRESULT CALLBACK procedure(HWND h, UINT msg, WPARAM w, LPARAM l) {
  switch (msg) {
  case WM_SIZE:
    if (w == SIZE_MINIMIZED && !smoke)
      ShowWindow(h, SW_HIDE);
    else
      resize();
    return 0;
  case WM_GETMINMAXINFO:
    reinterpret_cast<MINMAXINFO *>(l)->ptMinTrackSize = {820, 540};
    return 0;
  case WM_APP + 1:
    if (l == WM_LBUTTONUP) {
      ShowWindow(h, SW_RESTORE);
      SetForegroundWindow(h);
    }
    if (l == WM_RBUTTONUP) {
      HMENU menu = CreatePopupMenu();
      POINT p;
      GetCursorPos(&p);
      AppendMenuW(menu, 0, 1, L"Open Virtual 7.1");
      AppendMenuW(menu, 0, 2, L"Toggle engine");
      AppendMenuW(menu, 0, 3, L"Switch A/B");
      AppendMenuW(menu, 0, 4, L"Exit");
      SetForegroundWindow(h);
      auto selected = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_RIGHTBUTTON, p.x,
                                     p.y, 0, h, nullptr);
      DestroyMenu(menu);
      if (selected == 1)
        ShowWindow(h, SW_RESTORE);
      if (selected == 2 || selected == 3)
        post({{"op", selected == 2 ? "power" : "ab"}});
      if (selected == 4)
        DestroyWindow(h);
    }
    return 0;
  case WM_HOTKEY:
    post({{"op", w == 1 ? "power" : "ab"}});
    return 0;
  case WM_TIMER:
    if (w == 4) {
      if (ready && !audioRestarting && defaultOutput() != systemOutput) {
        try {
          scan(false);
        } catch (...) {
          issue("ERROR Failed to refresh system playback device");
        }
      }
      return 0;
    }
    if (w == saveTimer) {
      KillTimer(h, w);
      save();
      return 0;
    }
    if (w == 3) {
      DestroyWindow(h);
      return 0;
    }
    if (audioRestartProcess &&
        WaitForSingleObject(audioRestartProcess, 0) == WAIT_OBJECT_0) {
      GetExitCodeProcess(audioRestartProcess, &audioRestartExit);
      CloseHandle(audioRestartProcess);
      audioRestartProcess = nullptr;
      audioResumeAt = GetTickCount64() + 1500;
      audioResumeDeadline = audioResumeAt + 10000;
      post({{"op", "restartAudio"},
            {"busy", true},
            {"message", "Waiting for audio devices…"}});
    }
    if (audioResumeAt && GetTickCount64() >= audioResumeAt) {
      bool available = false;
      try {
        available = !devices(false).empty();
      } catch (...) {
      }
      if (available || GetTickCount64() >= audioResumeDeadline)
        resumeAfterAudioRestart();
      else
        audioResumeAt = GetTickCount64() + 500;
    }
    if (ready) {
      playMonitor.poll("playback", playback);
      micMonitor.poll("microphone", microphone);
      if (diagnostics.failed.exchange(false))
        post({{"op", "diagnostic"}, {"message", "Log file unavailable"}});
      if (IsWindowVisible(h))
        post({{"op", "stats"},
              {"play", stats(playback)},
              {"mic", stats(microphone)},
              {"error", audioError}});
    }
    if (setup && WaitForSingleObject(setup, 0) == WAIT_OBJECT_0) {
      DWORD code = 1;
      GetExitCodeProcess(setup, &code);
      CloseHandle(setup);
      setup = nullptr;
      diagnostics.write(std::string(code == 1 ? "ERROR " : "INFO ") +
                        "Driver setup exit " + std::to_string(code));
      post({{"op", "install"},
            {"busy", false},
            {"message", code == 0    ? "Installed. Restart Windows."
                        : code == 10 ? "Already installed."
                        : code == 11
                            ? "Restart and refresh to verify installation."
                            : "Setup cancelled or failed. Check PowerShell "
                              "policy and network."}});
    }
    return 0;
  case WM_DESTROY:
    playback.stop();
    microphone.stop();
    save();
    diagnostics.write("INFO Shutdown");
    diagnostics.close();
    if (setup)
      CloseHandle(setup);
    if (audioRestartProcess)
      CloseHandle(audioRestartProcess);
    Shell_NotifyIconW(NIM_DELETE, &tray);
    UnregisterHotKey(h, 1);
    UnregisterHotKey(h, 2);
    if (controller)
      controller->Close();
    view.Reset();
    controller.Reset();
    PostQuitMessage(smoke && saved.is_null() ? 1 : 0);
    return 0;
  }
  return DefWindowProcW(h, msg, w, l);
}
} // namespace
int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, LPWSTR command, int) {
  smoke = !wcscmp(command, L"--smoke");
  if (!smoke)
    if (HWND other = FindWindowW(L"V71Desktop", nullptr)) {
      ShowWindow(other, SW_RESTORE);
      SetForegroundWindow(other);
      return 0;
    }
  if (FAILED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED)))
    return 1;
  SetProcessDPIAware();
  wchar_t path[32768]{};
  GetModuleFileNameW(nullptr, path, 32768);
  exe = path;
  if (smoke)
    home = exe.parent_path() / L"smoke-data";
  else {
    if (FAILED(
            SHGetFolderPathW(nullptr, CSIDL_LOCAL_APPDATA, nullptr, 0, path)))
      return 1;
    home = fs::path(path) / L"Virtual71";
  }
  std::error_code ec;
  fs::create_directories(home, ec);
  if (ec)
    return 2;
  bool damaged = false;
  if (!smoke) {
    std::ifstream file(home / L"settings.json");
    if (file) {
      saved = Json::parse(file, nullptr, false);
      damaged = !saved.is_object() || !saved.contains("values") ||
                !saved["values"].is_array() || !saved.contains("toggles") ||
                !saved["toggles"].is_array();
      if (damaged)
        saved = nullptr;
    }
    if (!saved.is_object())
      saved = nullptr;
  }
  diagnostics.open(home, !saved.is_object() || !saved.contains("logging") ||
                             saved["logging"] != false);
  diagnostics.write("INFO Virtual 7.1 v" V71_VERSION " (" V71_COMMIT ") started");
  if (damaged)
    diagnostics.write("WARN Invalid settings file; using defaults");
  folder = L"C:\\Program Files\\EqualizerAPO\\config\\HeSuVi\\hrir";
  if (saved.contains("folder") && saved["folder"].is_string())
    folder = wide(saved["folder"].get<std::string>());
  WNDCLASSEXW wc{};
  wc.cbSize = sizeof(wc);
  wc.hInstance = instance;
  wc.lpfnWndProc = procedure;
  wc.lpszClassName = smoke ? L"V71Smoke" : L"V71Desktop";
  wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
  wc.hIcon = LoadIconW(instance, MAKEINTRESOURCEW(101));
  wc.hIconSm = static_cast<HICON>(LoadImageW(
      instance, MAKEINTRESOURCEW(101), IMAGE_ICON,
      GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), LR_SHARED));
  if (!wc.hIcon)
    wc.hIcon = LoadIconW(nullptr, IDI_APPLICATION);
  if (!wc.hIconSm)
    wc.hIconSm = wc.hIcon;
  RegisterClassExW(&wc);
  RECT screen{};
  SystemParametersInfoW(SPI_GETWORKAREA, 0, &screen, 0);
  auto dc = GetDC(nullptr);
  auto scale = GetDeviceCaps(dc, LOGPIXELSX) / 96.f;
  ReleaseDC(nullptr, dc);
  window = CreateWindowW(
      wc.lpszClassName, L"Virtual 7.1", WS_OVERLAPPEDWINDOW, CW_USEDEFAULT,
      CW_USEDEFAULT,
      std::min<LONG>(LONG(1172 * scale), screen.right - screen.left),
      std::min<LONG>(LONG(722 * scale), screen.bottom - screen.top), nullptr,
      nullptr, instance, nullptr);
  if (!window)
    return 3;
  if (smoke)
    SetTimer(window, 3, 15000, nullptr);
  else {
    tray.cbSize = sizeof tray;
    tray.hWnd = window;
    tray.uID = 1;
    tray.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP;
    tray.uCallbackMessage = WM_APP + 1;
    tray.hIcon = wc.hIconSm;
    wcscpy_s(tray.szTip, L"Virtual 7.1");
    if (!Shell_NotifyIconW(NIM_ADD, &tray) || wcscmp(command, L"--tray"))
      ShowWindow(window, SW_SHOW);
    if (!RegisterHotKey(window, 1, MOD_ALT | MOD_CONTROL | MOD_NOREPEAT, 'V'))
      diagnostics.write("WARN Hotkey Ctrl+Alt+V unavailable");
    if (!RegisterHotKey(window, 2, MOD_ALT | MOD_CONTROL | MOD_NOREPEAT, 'B'))
      diagnostics.write("WARN Hotkey Ctrl+Alt+B unavailable");
  }
  SetTimer(window, 1, 80, nullptr);
  SetTimer(window, 4, 2000, nullptr);
  if (FAILED(CreateCoreWebView2EnvironmentWithOptions(
          nullptr, (home / L"WebView").c_str(), nullptr, &environment)))
    fail();
  MSG msg{};
  while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
    TranslateMessage(&msg);
    DispatchMessageW(&msg);
  }
  CoUninitialize();
  return int(msg.wParam);
}
