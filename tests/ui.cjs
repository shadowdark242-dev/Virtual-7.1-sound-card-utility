const {chromium}=require('playwright'),assert=require('assert'),fs=require('fs')
;(async()=>{
const browser=await chromium.launch({channel:'chrome',headless:true})
try{
const p=await browser.newPage({viewport:{width:1152,height:700}})
p.setDefaultTimeout(2000)
p.on('pageerror',e=>{throw e})
const base=require('path').resolve(__dirname,'..')+'/'
await p.setContent(fs.readFileSync(base+'docs/prototype/index.html','utf8'))
await p.evaluate(()=>{
window.outgoing=[]
window.chrome.webview={postMessage:m=>outgoing.push(m),addEventListener:(_,fn)=>window.dispatchNative=fn}
})
await p.addScriptTag({content:fs.readFileSync(base+'win/bridge.js','utf8')})
await p.evaluate(()=>dispatchNative({data:{op:'devices',state:null,inputs:[{name:'Mic',id:'mic',channels:2},{name:'CABLE Output (VB-Audio Virtual Cable)',id:'stereo',channels:2}],outputs:[{name:'CABLE Input (VB-Audio Virtual Cable)',id:'cab',channels:8},{name:'Main Studio 24c',id:'out',channels:2}],folder:'hrir',profiles:['sonic-.wav']}}))
await p.click('#power')
assert.equal(await p.inputValue('#profile'),'sonic-.wav')
await p.click('#b')
assert.equal(await p.inputValue('#profile'),'')
await p.click('#a')
await p.click('[data-page=mic]')
await p.selectOption('#micInput .control select:first-of-type >> nth=0','mic').catch(()=>{})
await p.selectOption('#micOut','out')
await p.click('#micInput .switch')
await p.waitForTimeout(150)
let config=await p.evaluate(()=>outgoing.at(-1))

assert.equal(config.play.profile,'sonic-.wav')
assert.equal(config.play.src,'loop:cab')
assert.equal(config.play.dst,'@default')
assert.ok(config.mic.enabled)
await p.click('[data-page=mix]')
await p.selectOption('#source','stereo')
assert.equal(await p.inputValue('#source'),'loop:cab')
await p.selectOption('#source','loop:out')
assert.ok(await p.isVisible('#inputNotice'))
await p.selectOption('#source','loop:cab')
assert.ok(await p.isHidden('#inputNotice'))
for(let c=0;c<8;c++){
 await p.evaluate(c=>{
  const peaks=Array(10).fill(0);peaks[c]=.5;peaks[8]=.1;peaks[9]=.2
  const stream={n:8,cpu:10,ms:15,drops:0,peaks,error:''}
  dispatchNative({data:{op:'stats',play:stream,mic:stream,error:''}})
 },c)
 const cuts=await p.locator('.meter i').evaluateAll(nodes=>nodes.map(n=>parseFloat(n.style.getPropertyValue('--cut'))))
 const order=[0,1,2,3,6,7,4,5]
 assert.equal(cuts.slice(0,8).filter(x=>x<100).length,1)
 assert.ok(cuts[order.indexOf(c)]<11)
 assert.ok(cuts[8]>30&&cuts[9]>20)
}
// A saved stereo cable endpoint is migrated while the requested output stays.
for(const [format,count,disabled] of [['5.1',6,2],['Stereo',2,6],['7.1',8,0]]){
 await p.selectOption('#format',format)
 await p.waitForTimeout(65)
 assert.equal(await p.evaluate(()=>outgoing.at(-1).play.format),count)
 assert.equal(await p.locator('.strip input:disabled').count(),disabled)
}
await p.evaluate(()=>{
 const stream={n:8,cpu:10,ms:15,drops:0,peaks:Array(10).fill(0),error:'',sampleAvailable:true,testState:0}
 dispatchNative({data:{op:'stats',play:stream,mic:stream,error:''}})
})
await p.click('#test')
await p.waitForTimeout(65)
assert.equal(await p.evaluate(()=>outgoing.at(-1).play.test),8)
await p.evaluate(()=>{
 const stream={n:8,cpu:10,ms:15,drops:0,peaks:Array(10).fill(0),error:'',sampleAvailable:true,testState:1}
 dispatchNative({data:{op:'stats',play:stream,mic:stream,error:''}})
})
await p.evaluate(()=>{
 const stream={n:8,cpu:10,ms:15,drops:0,peaks:Array(10).fill(0),error:'',sampleAvailable:true,testState:2}
 dispatchNative({data:{op:'stats',play:stream,mic:stream,error:''}})
})
await p.waitForTimeout(65)
assert.equal(await p.evaluate(()=>outgoing.at(-1).play.test),-1)
await p.evaluate(()=>{
 const state=getState();state.devices[0]='stereo';state.power=true
 dispatchNative({data:{op:'devices',state,inputs:[{name:'CABLE Output (VB-Audio Virtual Cable)',id:'stereo',channels:2}],outputs:[{name:'CABLE Input (VB-Audio Virtual Cable)',id:'cab',channels:8},{name:'Main Studio 24c',id:'out',channels:2}],folder:'hrir',profiles:['sonic-.wav']}})
})
assert.equal(await p.inputValue('#source'),'loop:cab')
assert.equal(await p.inputValue('#dest'),'@default')
assert.ok(await p.locator('#power').evaluate(b=>b.classList.contains('active')))
async function systemOutput(id){
 await p.evaluate(id=>dispatchNative({data:{op:'devices',defaultOutput:id,inputs:[],
 outputs:[{id:'cab',name:'CABLE Input (VB-Audio Virtual Cable)',channels:8},
 {id:'out',name:'Headphones',channels:2},{id:'other',name:'Speakers',channels:2}],
 folder:'hrir',profiles:['sonic-.wav']}}),id)
}
await systemOutput('out')
assert.ok((await p.locator('#dest option:checked').innerText()).includes('Headphones'))
await systemOutput('other')
assert.equal(await p.inputValue('#dest'),'@default')
assert.ok((await p.locator('#dest option:checked').innerText()).includes('Speakers'))
await p.selectOption('#dest','out')
await systemOutput('other')
assert.equal(await p.inputValue('#dest'),'out')
await p.selectOption('#dest','@default')
await systemOutput('cab')
assert.ok((await p.innerText('#inputNotice')).includes('also the input'))
await p.click('#settings')
assert.ok(await p.isVisible('#showMetrics'))
await p.click('#showMetrics')
assert.ok(await p.isHidden('#performanceMetrics'))
assert.equal(await p.evaluate(()=>getState().showMetrics),false)
await p.evaluate(()=>{
 const s=getState()
 s.showMetrics=true
 putState(s)
})
assert.ok(await p.isVisible('#performanceMetrics'))
await p.click('#showMetrics')
await p.evaluate(()=>{
 const s=getState()
 delete s.showMetrics
 putState(s)
})
assert.ok(await p.isVisible('#performanceMetrics'))
await p.click('#restartAudio')
assert.ok(await p.isDisabled('#restartAudio'))
assert.ok(await p.evaluate(()=>outgoing.some(m=>m.op==='restartAudio')))
await p.evaluate(()=>dispatchNative({data:{op:'restartAudio',busy:false,message:'Windows Audio restarted. Devices refreshed.'}}))
assert.ok(await p.isEnabled('#restartAudio'))
assert.ok((await p.innerText('#restartAudioStatus')).includes('Devices refreshed'))
await p.click('#closeSettings')
console.log('Routing, saved endpoint migration and all eight input meter mappings passed.')
}finally{await browser.close()}
})()
