// Loaded only in the embedded desktop view.
clearInterval(previewTimer)
const send=(op,data={})=>window.chrome.webview.postMessage({op,...data})
const startSwitch=$('#preferences [aria-label="Start with Windows"]')
let audioRestartBusy=false
const micSwitch=$('#micInput .switch')
const micSource=$('#micInput select')
$('#micInput .control').style.columnGap='20px'
profile.insertAdjacentHTML('beforebegin','<input id="filter" type="search" placeholder="Search" aria-label="Search profiles" style="width:66px;padding:6px;background:#16232e;border:1px solid #53677b;border-radius:4px">')
$('#filter').oninput=()=>{
 const q=$('#filter').value.trim().toLowerCase()
 for(const opt of profile.options)opt.hidden=!opt.text.toLowerCase().includes(q)
}
$('#filter').onkeydown=e=>{
 if(e.key==='Enter'){
  const item=[...profile.options].find(opt=>!opt.hidden)
  if(item){profile.value=item.value;profile.onchange()}
 }
}
$('#star').addEventListener('click',()=>{
 profile.selectedOptions[0].text=(favorites.has(profile.value)?'★ ':'')+(profile.value||'Studio · Built-in')
})
const micMode=all('#micInput select')[1]
const micOut=document.createElement('select')
micOut.id='micOut'
micOut.setAttribute('aria-label','Processed microphone output')
// Microphone panel: Input (the real microphone), Output (where the processed
// voice goes) and a hint naming the device to pick in chat apps.
$('#micInput h2').firstChild.textContent='Microphone'
const micGain=$('#micInput input[type=range]')
const micInputLabel=micSource.closest('label')
micInputLabel.firstChild.textContent='Input'
const micOutLabel=document.createElement('label')
micOutLabel.append('Output',micOut)
micInputLabel.after(micOutLabel)
micOut.style.cssText='min-width:0'
micInputLabel.parentElement.insertAdjacentHTML('beforeend','<small id="micHint" style="grid-column:1/-1;color:#9fb3c6;line-height:1.4"></small>')
let micOutputs=[], micInputs=[], micProfiles={}, micCurrent=''
const baseName=n=>(n||'').split(' · ')[0]
const deviceTag=n=>(baseName(n).match(/\(([^()]*)\)\s*$/)||[])[1]||''
const isVirtual=tag=>/VB-Audio|Voicemeeter|Steam Streaming|Virtual Cable/i.test(tag)
function micConflict(out){
 // The cable feeding the surround engine and the microphone's own device
 // cannot take the processed voice without mixing or feedback.
 const src=inputDevices.find(x=>x.id===$('#source').value)
 const tag=deviceTag(out.name)
 if(src&&tag&&deviceTag(src.name)===tag)return 'used by surround'
 const mic=micInputs.find(x=>x.id===micSource.value)
 if(mic&&tag&&deviceTag(mic.name)===tag)return 'same device as input'
 return ''
}
function refreshMicOutputs(){
 for(const opt of micOut.options){
  const out=micOutputs.find(x=>x.id===opt.value)
  if(!out)continue
  const conflict=micConflict(out)
  opt.textContent=baseName(out.name)+' · '+(conflict||(isVirtual(deviceTag(out.name))?'for chat':'monitor'))
  opt.disabled=!!conflict
 }
 if(micOut.selectedOptions[0]?.disabled)micOut.value=''
 micHint()
}
function micHint(){
 const out=micOutputs.find(x=>x.id===micOut.value)
 const tag=out?deviceTag(out.name):''
 const rec=isVirtual(tag)&&micInputs.find(x=>deviceTag(x.name)===tag)
 $('#micHint').textContent=!out?'Choose where to send the processed microphone.':
  rec?'In Discord, OBS or a game, choose “'+baseName(rec.name)+'” as the microphone.':
  'Monitoring only: chat apps cannot record from this device. Choose a virtual cable to use the processed voice in chat.'
}
function saveMic(){
 if(micCurrent)micProfiles[micCurrent]={output:micOut.value,routing:micMode.selectedIndex,gain:+micGain.value}
}
function loadMic(){
 micCurrent=micSource.value
 const p=micProfiles[micCurrent]
 if(p){
  if([...micOut.options].some(o=>o.value===p.output))micOut.value=p.output
  micMode.selectedIndex=p.routing??0
  micGain.value=p.gain??0
  micGain.oninput?.()
 }
 refreshMicOutputs()
}
micSource.addEventListener('change',()=>{saveMic();loadMic()})
for(const el of [micOut,micMode])el.addEventListener('change',()=>{saveMic();micHint()})
micGain.addEventListener('input',saveMic)
$('header small').textContent='WASAPI'
$('#preferences small').textContent='Ctrl+Alt+V · Toggle engine    /    Ctrl+Alt+B · Switch A/B'
$('#installStatus').textContent='Official setup requires administrator approval and a restart.'
$('#log').textContent='Virtual 7.1 started'
$('#preferences details').insertAdjacentHTML('beforebegin','<button id="logs">Open diagnostic logs</button>')
$('#logs').onclick=()=>send('logs')
$('#restartAudio').onclick=()=>{
 if(audioRestartBusy)return
 stopTest()
 audioRestartBusy=true
 $('#restartAudio').disabled=true
 $('#restartAudioStatus').textContent='Waiting for administrator approval…'
 send('restartAudio')
}
addEventListener('error',e=>send('diagnostic',{message:String(e.message)+' line '+e.lineno}))
addEventListener('unhandledrejection',e=>send('diagnostic',{message:String(e.reason)}))
$('#folder').insertAdjacentHTML('afterend','<div class="row"><button id="browse">Browse…</button><button id="refresh">Refresh</button><button id="sound">Windows Sound</button></div><small id="advice"></small>')
$('#preferences').style.maxHeight='94vh'
$('#folder').onchange=()=>send('scan',{folder:$('#folder').value})
$('#browse').onclick=()=>send('browse')
$('#refresh').onclick=()=>send('scan',{folder:$('#folder').value})
$('#sound').onclick=()=>send('sound')
$('#sound').insertAdjacentHTML('afterend','<button id="cableFormat">Set 7.1</button>')
$('#cableFormat').onclick=()=>send('format')
$('#sound').parentElement.style.flexWrap='wrap'
$('#installCable').onclick=()=>{send('install');$('#installCable').disabled=true}
startSwitch.addEventListener('click',()=>send('startup',{enabled:on(startSwitch)}))
$('#format').value='Auto'
set(power,false)
micSwitch.click()
$('#eq .flat').click()
$('#effects .active').click()
$('#bank input[aria-label="Master gain"]').value=-12
all('.track input').at(-1).oninput()
$('#audioFormat').textContent='DSP · 48 kHz'
$('#dropouts').textContent='Idle'
$('#test').title='Play a noise burst on each speaker in turn at the current master level'
const order=[0,1,2,3,6,7,4,5]
const channelNames=['Front left','Front right','Center','Subwoofer','Side left','Side right','Rear left','Rear right']
$('#mix h2 small').textContent='Channel level · Gain dB'
strips.forEach((s,i)=>s.title=i<8?channelNames[i]+' · level before fader':'Stereo output after processing')
const testButton=$('#test')
let sampleAvailable=false, voiceTest=false, voiceStarted=false, captureChannels=8, previousLayout=''
function layout(){
 const mode=$('#format').value
 return mode==='Auto'?(captureChannels>0?captureChannels:8):mode==='Stereo'?2:mode==='5.1'?6:8
}
function channelEnabled(i){
 const mode=layout()
 return i===8||mode===8||mode===6&&i<6||mode<=2&&(on($('#upmix'))||i<2)
}
function refreshLayout(){
 const key=layout()+':'+on($('#upmix'))
 if(key===previousLayout)return
 previousLayout=key
 strips.forEach((strip,i)=>{
  const enabled=channelEnabled(i)
  strip.style.opacity=enabled?'1':'.38'
  strip.querySelectorAll('button,input').forEach(control=>control.disabled=!enabled)
  if(i<8){
   all('.speaker')[i].style.opacity=enabled?'1':'.30'
   if(!enabled)meter(i,0)
  }
 })
}
$('#format').addEventListener('change',refreshLayout)
$('#upmix').addEventListener('click',refreshLayout)
$('.route').insertAdjacentHTML('afterend','<div id="inputNotice" role="status" hidden style="padding:6px 18px;color:#ffcd85;background:#24313e;font-size:12px"></div>')
let inputDevices=[],cableLoop='',systemOutput=''
function checkSource(){
 const selected=inputDevices.find(x=>x.id===$('#source').value)
 const notice=$('#inputNotice')
 if($('#source').value==='loop:'+($('#dest').value==='@default'?systemOutput:$('#dest').value)){
  notice.textContent='The selected output is also the input. Choose your headphones or speakers as output.'
  notice.hidden=!$('#mic').hidden
 }else if(selected&&selected.channels<8){
  notice.textContent=selected.channels+' input channels detected. Choose CABLE Input · 7.1 input for eight-channel audio.'
  notice.hidden=!$('#mic').hidden
 }else notice.hidden=true
}
function correctCableSource(){
 const selected=inputDevices.find(x=>x.id===$('#source').value)
 if(selected&&selected.channels===2&&selected.name.includes('CABLE Output (VB-Audio Virtual Cable)')&&cableLoop){
  $('#source').value=cableLoop
  logEvent('Selected 8-channel CABLE Input instead of the stereo CABLE Output.')
 }
 checkSource()
}
$('#source').addEventListener('change',correctCableSource)
$('#dest').addEventListener('change',checkSource)
$('#source').addEventListener('change',refreshMicOutputs)
all('nav button').forEach(b=>b.addEventListener('click',checkSource))
const configInputs=all('input[type=range],.preset,#format')
const toggles=all('article .switch,.strip button,#logging')
function getState(){
 return {values:configInputs.map(b=>b.value),toggles:toggles.map(on),power:on(power),logging:on($('#logging')),showMetrics:on($('#showMetrics')),
  devices:[$('#source'),$('#dest'),micSource,micOut].map(b=>b.value),
  micProfiles:(saveMic(),micProfiles),
  folder:$('#folder').value,profiles:slots.map(i=>profile.options[i]?.value||''),slot,favorites:[...favorites],pos}
}
function putState(s){
 if(!s?.values)return
 set($('#showMetrics'),s.showMetrics!==false)
 $('#performanceMetrics').hidden=!on($('#showMetrics'))
 toggles.forEach((b,i)=>{if(b!==micSwitch&&typeof s.toggles[i]==='boolean'&&s.toggles[i]!==on(b))b.click()})
 configInputs.forEach((b,i)=>{
  if(s.values[i]===undefined)return
  b.value=s.values[i]
  if(b.type==='range')b.oninput?.()
 })
 configInputs.forEach((b,i)=>{if(b.matches('.preset'))b.value=s.values[i]})
 playbackEq.redraw();micEq.redraw()
 s.pos?.forEach(([x,y],i)=>move(i,x,y))
 set(power,!!s.power)
}
function options(select,list,chosen,fallback=0){
 select.replaceChildren(...list.map(x=>new Option(x.name,x.id)))
 const i=list.findIndex(x=>x.id===chosen)
 select.selectedIndex=i>=0?i:Math.max(0,fallback)
}
function populate(m){
 const state='state' in m?(m.state||{}):getState()
 const [src,dst,input,output]=state.devices||[]
 const disconnected={id:'',name:'Select device…'}
 const outs=m.outputs
 systemOutput=m.defaultOutput||''
 const cable=outs.find(x=>x.name.includes('CABLE Input'))
 cableLoop=cable?.channels===8?'loop:'+cable.id:''
 const loop=outs.map(x=>({name:x.name+(x===cable&&cableLoop?' · 7.1 input':' · Loopback'),id:'loop:'+x.id,channels:x.channels}))
 const physical=outs.filter(x=>!x.name.includes('CABLE Input'))
 const sources=[disconnected,...loop,...m.inputs]
 options($('#source'),sources,src,src?0:sources.findIndex(x=>x.id==='loop:'+cable?.id))
 inputDevices=sources
 correctCableSource()
 const corrected=src!==$('#source').value&&$('#source').value===cableLoop&&
  m.inputs.some(x=>x.id===src&&x.channels===2&&x.name.includes('CABLE Output (VB-Audio Virtual Cable)'))
 const current=outs.find(x=>x.id===systemOutput)
 const destinations=[{id:'@default',name:'System output · '+(current?.name||'No playback device')},disconnected,...physical]
 options($('#dest'),destinations,dst??'@default',dst?1:0)
 options(micSource,[disconnected,...m.inputs],input)
 options(micOut,[{id:'',name:'Choose output…'},...outs],output)
 micOutputs=outs
 micInputs=m.inputs
 if(state.micProfiles)micProfiles={...state.micProfiles}
 micCurrent=''
 loadMic()
 $('#folder').value=m.folder
 favorites.clear();state.favorites?.forEach(x=>favorites.add(x))
 const profiles=['',...m.profiles].map(id=>({id,name:(favorites.has(id)?'★ ':'')+(id||'Studio · Built-in')}))
 options(profile,profiles,state.profiles?.[0]??'sonic-.wav')
 $('#filter').oninput()
 slots[0]=profile.selectedIndex
 slots[1]=Math.max(0,profiles.findIndex(x=>x.id===(state.profiles?.[1]??'')))
 if('state' in m){
  if(m.state)putState(state)
  if((src!==$('#source').value&&!corrected)||dst!==$('#dest').value)set(power,false)
  set(startSwitch,m.startup)
 }
 ;(state.slot?$('#b'):$('#a')).click()
 $('#installCable').disabled=!!cable
 $('#cableFormat').disabled=!cable||cable.name.includes('8 ch / 24 bit / 48000 Hz')
 $('#installStatus').textContent=cable?'VB-Cable detected.':'Download the official package and confirm setup.'
 $('#advice').textContent=(cable?cable.name:'No CABLE Input')+' · Target 8 ch / 24 bit / 48 kHz. Disable existing surround processing on this path to avoid double processing.'
 status()
 refreshLayout()
}
function fx(selector,index,off){
 const panel=$(selector)
 return on(panel.querySelector('.switch'))?+panel.querySelectorAll('input')[index].value:off
}
function eqValues(panel){
 return [...panel.querySelectorAll('.band input')].map(b=>on(panel.querySelector('.switch'))?+b.value:0)
}
function config(){
 const solo=strips.some((s,i)=>channelEnabled(i)&&s.querySelector('.solo.active'))
 const gains=[...order,8].map(i=>{
  const s=strips[i]
  if(s.querySelector('.mute.active')||(i<8&&solo&&!s.querySelector('.solo.active')))return 0
  return 10**(+s.querySelector('input').value/20)
 })
 const pan=order.map(i=>i===3?0:Math.max(-1,Math.min(1,(pos[i][0]-point(angles[i],128)[0])/128)))
 const distance=order.map(i=>i===3?1:128/Math.hypot(pos[i][0]-170,pos[i][1]-170))
 const state=getState()
 const [src,dst,input,output]=state.devices
 const active=on(power)
 const mic=on(micSwitch)
 return {state,play:{enabled:active,src,dst,profile:profile.value,gains,pan,distance,
  eq:eqValues(playbackEq),surround:on($('#surround')),upmix:on($('#upmix')),
  match:on($('[aria-label="Match loudness"]')),limit:on($('[aria-label="Limiter"]')),
  format:({'7.1':8,'5.1':6,Stereo:2,Auto:0})[$('#format').value],test:voiceTest?8:order[testing]??-1,
  bass:fx('#effects article:first-child',0,0)/100,clarity:fx('#effects article:nth-child(2)',0,0)/100,threshold:fx('#effects article:last-child',0,0)},
  mic:{enabled:active&&mic,src:input,dst:output,routing:micMode.selectedIndex,gain:10**(+$('#micInput input').value/20),
  eq:eqValues(micEq),suppression:fx('#micFx article:first-child',0,0)/100,transient:fx('#micFx article:first-child',1,0)/100,
  gate:fx('#micFx article:nth-child(2)',0,-100),release:fx('#micFx article:nth-child(2)',1,120),
  threshold:fx('#micFx article:last-child',0,0),ratio:fx('#micFx article:last-child',1,3)}}
}
let ready=false,last='',lastError=''
function syncAudio(){
 if(!ready)return
 const data=config(),key=JSON.stringify(data)
 if(key!==last){last=key;send('configure',data)}
}
let pending=false
function schedule(){
 if(pending)return
 pending=true
 setTimeout(()=>{pending=false;syncAudio()},32)
}
for(const action of ['input','change','click','dblclick','pointerup','keydown'])document.addEventListener(action,schedule)
document.addEventListener('pointermove',e=>{if(e.buttons&&e.target.closest('.speaker'))schedule()})
const previewChannel=showChannel
showChannel=i=>{
 if(i<0)voiceTest=false
 previewChannel(i)
 if(i>=0)$('#hint').textContent='Test · '+channelNames[i]
 schedule()
}
const toneTest=testButton.onclick
testButton.onclick=()=>{
 if(voiceTest||testing>=0){stopTest();return}
 if(!sampleAvailable){toneTest();return}
 voiceTest=true
 voiceStarted=false
 testButton.querySelector('span').textContent='Stop test'
 $('#hint').textContent='Playing 7.1 test…'
 schedule()
}
function meter(i,peak){
 const m=all('.meter i')[i]
 m.style.setProperty('--cut',Math.min(100,Math.max(0,-20*Math.log10(peak||1e-6)*100/60))+'%')
}
window.chrome.webview.addEventListener('message',({data:m})=>{
 if(m.op==='devices'){populate(m);ready=true;last='';syncAudio()}
 if(m.op==='power')power.click()
 if(m.op==='ab')(slot?$('#a'):$('#b')).click()
 if(m.op==='install'){
  $('#installStatus').textContent=m.message;$('#installCable').disabled=m.busy
  logEvent(m.message)
 }
 if(m.op==='restartAudio'){
  audioRestartBusy=m.busy
  $('#restartAudio').disabled=m.busy
  $('#restartAudioStatus').textContent=m.message
  if(!m.busy)logEvent(m.message)
 }
 if(m.op==='error'){logEvent(m.message);$('#advice').textContent=m.message}
 if(m.op==='diagnostic')logEvent(m.message)
 if(m.op==='stats'){
  const stream=$('#mic').hidden?m.play:m.mic
  $('#status').textContent=audioRestartBusy?'Restarting Windows Audio…':m.error||(!on(power)?'Engine off':stream.error?'WASAPI '+stream.error:stream.n?'● Streaming':'Idle')
  $('#status').style.color=m.error||stream.error?'#ffa680':'#76d7bb'
  if(stream.error&&lastError!==stream.error)logEvent('Audio error '+stream.error)
  lastError=stream.error
  captureChannels=m.play.n||captureChannels
  refreshLayout()
  if($('#mic').hidden){
   const d=m.play.detected||0
   const shown=d===8?'Auto 7.1':d===6?'Auto 5.1':d===2?'Auto stereo · bypass':layout()===8?'7.1':layout()===6?'5.1':'Stereo'
   $('#channels').textContent=stream.n?stream.n+' in · '+shown+(on($('#upmix'))&&layout()<=2?' upmix':'')+' → 2 out':'Playback'
  }
  checkSource()
  if(on($('#showMetrics'))){
   $('#latencyMetric').textContent='Est. '+stream.ms+' ms'
   $('#dspMetric').textContent='DSP '+(stream.cpu/10).toFixed(1)+'%'
  }
  $('#dropouts').textContent=stream.drops+' discontinuities'
  if(!$('#mix').hidden){
   [...order,8,9].forEach((n,i)=>meter(i,channelEnabled(Math.min(i,8))?m.play.peaks[n]:0))
   if(voiceTest){
    const active=order.map((n,i)=>channelEnabled(i)&&m.play.peaks[n]>.025)
    all('.speaker').forEach((speaker,i)=>speaker.classList.toggle('lit',active[i]))
    const names=channelNames.filter((_,i)=>active[i])
    $('#hint').textContent=names.length?'Test · '+names.join(' / '):'Playing 7.1 test…'
   }
  }
  sampleAvailable=!!m.play.sampleAvailable
  if(m.play.testState===1)voiceStarted=true
  if(voiceTest&&((voiceStarted&&m.play.testState===2)||m.play.testState===3||!m.play.n))stopTest()
  testButton.disabled=!m.play.n
  testButton.title=sampleAvailable?'Play a noise burst on each speaker in turn':'Test unavailable; play channel bursts'
 }
})
refreshLayout()
send('ready')
