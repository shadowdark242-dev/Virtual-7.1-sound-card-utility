// Loaded only in the embedded desktop view.
clearInterval(previewTimer)
const send=(op,data={})=>window.chrome.webview.postMessage({op,...data})
const startSwitch=$('#preferences .switch')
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
$('#micInput h2').insertBefore(micOut,micSwitch)
micOut.style.cssText='max-width:50%;margin-left:auto;height:29px;font-weight:400'
micSwitch.style.marginLeft='0'
$('header small').textContent='WASAPI'
$('#preferences small').textContent='Ctrl+Alt+V · Toggle engine    /    Ctrl+Alt+B · Switch A/B'
$('#installStatus').textContent='Official setup requires administrator approval and a restart.'
$('#log').textContent='Virtual 7.1 started'
$('#preferences details').insertAdjacentHTML('beforebegin','<button id="logs">Open diagnostic logs</button>')
$('#logs').onclick=()=>send('logs')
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
$('footer span:nth-child(3)').textContent='DSP · 48 kHz'
$('footer span:last-child').textContent='Idle'
$('#test').title='Play quiet test tones through all channels'
const order=[0,1,2,3,6,7,4,5]
$('#mix h2 small').textContent='Input peaks · Gain dB'
strips.forEach((s,i)=>s.title=i<8?'Cable input level before gain and mute':'Stereo output after processing')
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
all('nav button').forEach(b=>b.addEventListener('click',checkSource))
const configInputs=all('input[type=range],.preset,#format')
const toggles=all('article .switch,.strip button,#logging')
function getState(){
 return {values:configInputs.map(b=>b.value),toggles:toggles.map(on),power:on(power),logging:on($('#logging')),
  devices:[$('#source'),$('#dest'),micSource,micOut].map(b=>b.value),
  folder:$('#folder').value,profiles:slots.map(i=>profile.options[i]?.value||''),slot,favorites:[...favorites],pos}
}
function putState(s){
 if(!s?.values)return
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
 options(micOut,[{id:'',name:'Route mic to…'},...outs],output)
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
}
function fx(selector,index,off){
 const panel=$(selector)
 return on(panel.querySelector('.switch'))?+panel.querySelectorAll('input')[index].value:off
}
function eqValues(panel){
 return [...panel.querySelectorAll('.band input')].map(b=>on(panel.querySelector('.switch'))?+b.value:0)
}
function config(){
 const solo=$('.solo.active')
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
  format:({'7.1':8,'5.1':6,Stereo:2,Auto:0})[$('#format').value],test:order[testing]??-1,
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
showChannel=i=>{previewChannel(i);schedule()}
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
 if(m.op==='error'){logEvent(m.message);$('#advice').textContent=m.message}
 if(m.op==='diagnostic')logEvent(m.message)
 if(m.op==='stats'){
  const stream=$('#mic').hidden?m.play:m.mic
  $('#status').textContent=m.error||(!on(power)?'Engine off':stream.error?'WASAPI '+stream.error:stream.n?'● Streaming':'Idle')
  $('#status').style.color=m.error||stream.error?'#ffa680':'#76d7bb'
  if(stream.error&&lastError!==stream.error)logEvent('Audio error '+stream.error)
  lastError=stream.error
  if($('#mic').hidden)$('#channels').textContent=stream.n?stream.n+' ch → Stereo':'Playback'
  checkSource()
  $('footer span:nth-child(4)').textContent='Est. '+stream.ms+' ms'
  $('footer span:nth-child(5)').textContent='DSP '+(stream.cpu/10).toFixed(1)+'%'
  $('footer span:last-child').textContent=stream.drops+' discontinuities'
  if(!$('#mix').hidden)[...order,8,9].forEach((n,i)=>meter(i,m.play.peaks[n]))
  $('#test').disabled=!m.play.n
 }
})
send('ready')
