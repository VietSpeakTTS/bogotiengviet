/* Local DOM-model verification. This does not render CSS or substitute for browser QA. */
const fs=require('node:fs'),path=require('node:path'),vm=require('node:vm'),assert=require('node:assert/strict');
const html=fs.readFileSync(path.join(__dirname,'bogotiengviet-prototype.html'),'utf8');
const script=html.match(/<script>([\s\S]*?)<\/script>/)[1];
new vm.Script(script);
const decode=s=>s.replace(/&amp;/g,'&').replace(/&lt;/g,'<').replace(/&gt;/g,'>').replace(/&quot;/g,'"').replace(/&#39;/g,"'");
let doc;
class Element{
 constructor(tag,attrs={}){this.tagName=tag.toUpperCase();this.attrs=attrs;this.children=[];this.listeners={};this._text='';this._value=null;this.checked=Object.hasOwn(attrs,'checked');this.disabled=Object.hasOwn(attrs,'disabled');this.hidden=Object.hasOwn(attrs,'hidden');this.selectionStart=0;this.selectionEnd=0;this.tabIndex=Number(attrs.tabindex||0);this.open=false;}
 get id(){return this.attrs.id||'';}set id(v){this.attrs.id=v;}get dataset(){return Object.fromEntries(Object.entries(this.attrs).filter(([k])=>k.startsWith('data-')).map(([k,v])=>[k.slice(5).replace(/-([a-z])/g,(_,x)=>x.toUpperCase()),v]));}
 get type(){return this.attrs.type||'';}set type(v){this.attrs.type=v;}get className(){return this.attrs.class||'';}set className(v){this.attrs.class=v;}
 get classList(){return{add:(c)=>{this.className=[...new Set(this.className.split(/\s+/).filter(Boolean).concat(c))].join(' ');},remove:(c)=>{this.className=this.className.split(/\s+/).filter(x=>x!==c).join(' ');}};}
 get textContent(){return this._text+this.children.map(c=>c.textContent).join('');}set textContent(v){this._text=String(v);this.children=[];}
 get value(){if(this._value!==null)return this._value;if(this.tagName==='TEXTAREA')return this.textContent;if(this.tagName==='SELECT'){const options=this.children.filter(c=>c.tagName==='OPTION');return (options.find(x=>Object.hasOwn(x.attrs,'selected'))||options[0])?.attrs.value||options[0]?.textContent||'';}return this.attrs.value||'';}set value(v){this._value=String(v);}
 setAttribute(k,v){this.attrs[k]=String(v);}getAttribute(k){return this.attrs[k]??null;}append(...items){for(const item of items){item.parent=this;this.children.push(item);}}replaceChildren(...items){this.children=[];this._text='';this.append(...items);}remove(){if(this.parent)this.parent.children=this.parent.children.filter(x=>x!==this);}
 addEventListener(type,fn){(this.listeners[type]??=[]).push(fn);}emit(type,extra={}){const e={target:this,preventDefault(){this.defaultPrevented=true;},defaultPrevented:false,...extra};for(const fn of this.listeners[type]||[])fn(e);return e;}click(){this.emit('click');}focus(){doc.activeElement=this;}scrollIntoView(){}showModal(){this.open=true;}close(){this.open=false;}setSelectionRange(s,e){this.selectionStart=s;this.selectionEnd=e;}setRangeText(t,s,e){this.value=this.value.slice(0,s)+t+this.value.slice(e);this.setSelectionRange(s+t.length,s+t.length);}
 reset(){for(const e of walk(this)){e._value=null;e.checked=Object.hasOwn(e.attrs,'checked');}}
}
function walk(el){return [el,...el.children.flatMap(walk)];}
function matches(el,s){if(s.startsWith('.'))return el.className.split(/\s+/).includes(s.slice(1));if(s.startsWith('[')){const m=s.match(/^\[([^=\]]+)(?:=([^\]]+))?\]$/);return !!m&&Object.hasOwn(el.attrs,m[1])&&(m[2]===undefined||el.attrs[m[1]]===m[2]);}return el.tagName===s.toUpperCase();}
const root=new Element('body'),stack=[root];const body=html.match(/<body>([\s\S]*?)<script>/)[1];
const voids=new Set(['input','meta','link','br','hr','img','use']);
for(const token of body.matchAll(/<!--[\s\S]*?-->|<\/?[a-zA-Z][^>]*>|[^<]+/g)){const str=token[0];if(str.startsWith('<!--'))continue;if(str.startsWith('</')){const name=str.slice(2,-1).trim().toUpperCase();let i=stack.length-1;while(i>0&&stack[i].tagName!==name)i--;if(i>0)stack.length=i;continue;}if(str.startsWith('<')){const name=str.match(/^<([\w-]+)/)[1].toLowerCase(),attrs={};const at=str.slice(name.length+1).replace(/\/?\s*>$/,'');for(const m of at.matchAll(/([^\s=]+)(?:\s*=\s*(?:"([^"]*)"|'([^']*)'|([^\s"'>]+)))?/g)){attrs[m[1]]=decode(m[2]??m[3]??m[4]??'');}const e=new Element(name,attrs);stack.at(-1).append(e);if(!voids.has(name)&&!str.endsWith('/>'))stack.push(e);}else{const n=new Element('#text');n.textContent=decode(str);stack.at(-1).append(n);}}
doc={body:root,activeElement:null,getElementById:id=>walk(root).find(e=>e.id===id)||null,querySelectorAll:q=>walk(root).filter(e=>matches(e,q)),querySelector:q=>walk(root).find(e=>matches(e,q))||null,createElement:tag=>new Element(tag),createTextNode:text=>{const n=new Element('#text');n.textContent=text;return n;}};
const storage=new Map(),localStorage={getItem:k=>storage.get(k)||null,setItem:(k,v)=>storage.set(k,v),removeItem:k=>storage.delete(k)};
const win={};const context={document:doc,window:win,localStorage,Intl,URL,Blob,console,JSON,Math,Date,Object,Array,Map,Set,String,Error,setTimeout:()=>1,clearTimeout:()=>{}};
vm.runInNewContext(script,context,{filename:'prototype-inline.js'});
const $=id=>doc.getElementById(id),all=q=>doc.querySelectorAll(q);const checks=[];const ok=name=>checks.push(name);
function fill(id,v){$(id).value=v;$(id).setSelectionRange(v.length,v.length);$(id).emit('input');}
function type(id,text){for(const c of text){const e=$(id).emit('beforeinput',{inputType:c==='\n'?'insertLineBreak':'insertText',data:c,isComposing:false});assert.equal(e.defaultPrevented,true);}}
function change(el,value){if(el.type==='checkbox')el.checked=value;else el.value=value;el.emit('change');}
function submit(id){$(id).emit('submit');}
assert.equal(all('[role=tab]').length,6);ok('Six tab controls initialized');
assert.match($('home-hints').textContent,/ơ = o \+ w/);assert.match($('home-hints').textContent,/ô = o \+ o/);ok('Home teaching bar formulas');
fill('home-editor','');type('home-editor','ow');assert.equal($('home-editor').value,'ơ');ok('beforeinput path: ow → ơ');
fill('home-editor','');type('home-editor','O');$('home-hints').children[0].click();assert.equal($('home-editor').value,'Ơ');ok('Uppercase formula and clickable suggestion');
for(const [input,out]of[['dowwnload','download'],['tooo','too'],['mixx','mix'],['tieengs','tiếng'],['tieseng','tiếng']]){fill('home-editor','');type('home-editor',input);assert.equal($('home-editor').value,out);}ok('Telex examples and repeated-key escape');
$('home-editor').emit('beforeinput',{inputType:'deleteContentBackward',isComposing:false});assert.equal($('home-editor').value,'tiến');$('home-editor').emit('keydown',{ctrlKey:true,key:'z'});assert.equal($('home-editor').value,'tiếng');ok('Visible Backspace and undo');
all('[data-method]').find(e=>e.dataset.method==='vni').click();fill('home-editor','');type('home-editor','o');assert.match($('home-hints').textContent,/o \+ 7/);fill('home-editor','');type('home-editor','tie6ng1');assert.equal($('home-editor').value,'tiếng');ok('VNI hints and typing');
all('[data-method]').find(e=>e.dataset.method==='telex').click();fill('home-editor','');type('home-editor','tphcm ');assert.equal($('home-editor').value,'thành phố hồ chí minh ');ok('Macro expands raw alias with single trailing Space');
change(all('[data-bind]').find(e=>e.dataset.bind==='macro'),false);assert.ok(all('[data-bind]').filter(e=>e.dataset.bind==='macro').every(e=>!e.checked));change(all('[data-bind]').find(e=>e.dataset.bind==='macro'),true);assert.ok(all('[data-bind]').filter(e=>e.dataset.bind==='macro').every(e=>e.checked));ok('Duplicate macro checkbox synchronization');
$('tab-dictionary').click();assert.equal($('page-dictionary').hidden,false);assert.equal($('page-home').hidden,true);ok('Tab switching changes visible panel');
fill('dict-key','demo');fill('dict-value','<img src=x onerror=alert(1)> Xin chào');submit('dict-form');assert.match($('dict-body').textContent,/<img src=x onerror=alert\(1\)> Xin chào/);assert.ok(!walk($('dict-body')).some(e=>e.tagName==='IMG'));ok('Dictionary create and safe text rendering');
fill('dict-search','demo');assert.equal($('dict-body').children.length,1);walk($('dict-body')).find(e=>e.tagName==='BUTTON'&&e.textContent==='Sửa').click();fill('dict-value','Xin chào Việt Nam');submit('dict-form');assert.match($('dict-body').textContent,/Xin chào Việt Nam/);ok('Dictionary search and update');
fill('dict-key','demo');fill('dict-value','trùng');submit('dict-form');assert.match($('dict-error').textContent,/đã tồn tại/);ok('Duplicate alias rejected');
fill('profile-exe','code.exe');$('profile-output').value='compat';submit('profile-form');assert.match($('profile-body').textContent,/code.exe/);ok('Application profile create');
fill('speech-endpoint','https://example.com/tts');fill('speech-key','DEMO_SECRET_MUST_NOT_PERSIST');submit('speech-form');assert.match($('speech-form-status').textContent,/chưa kiểm tra/);assert.ok(!localStorage.getItem('bogotiengviet-prototype-v1').includes('DEMO_SECRET'));ok('Speech config saves only in memory, does not persist secret');
change(all('[data-bind]').find(e=>e.dataset.bind==='speech'),true);fill('home-editor','');type('home-editor','demo ');assert.equal($('home-editor').value,'Xin chào Việt Nam ');assert.equal(win.BGTV_DEMO.getSpeechEvents()[0].text,'Xin chào Việt Nam');ok('Final macro text is used by simulated speech event');
win.BGTV_DEMO.runDemo('download');assert.equal($('learn-editor').value,'download');assert.equal($('trace-body').children.length,9);ok('Guided example produces trace for all keys');
$('home-editor').emit('compositionstart');const ime=$('home-editor').emit('beforeinput',{inputType:'insertText',data:'a',isComposing:true});assert.equal(ime.defaultPrevented,false);$('home-editor').emit('compositionend');ok('External IME composition is not intercepted');
assert.ok(!/\bfetch\s*\(|XMLHttpRequest|WebSocket|https?:\/\/[^\s"']+\.js/.test(script));ok('No network API calls in prototype source');
const canonicalSample=JSON.parse(fs.readFileSync(path.join(__dirname,'..','database','macro-import-example.json'),'utf8'));
const importedSample=win.BGTV_DEMO.parseMacroDocument(canonicalSample);assert.equal(importedSample.length,3);assert.equal(importedSample[0].key,'tphcm');assert.equal(importedSample[0].value,'thành phố hồ chí minh');
const exportedSample=JSON.parse(JSON.stringify(win.BGTV_DEMO.exportMacroDocument(importedSample)));assert.deepEqual(exportedSample,canonicalSample);
const adaptSample=JSON.parse(JSON.stringify(canonicalSample));adaptSample.entries[0].case_policy='adapt';adaptSample.entries[0].enabled=false;
assert.deepEqual(JSON.parse(JSON.stringify(win.BGTV_DEMO.exportMacroDocument(win.BGTV_DEMO.parseMacroDocument(adaptSample)))),adaptSample);ok('Actual database sample imports and canonical export round-trips preserve/adapt and enabled');
for(const patch of[{scope:'profile'},{triggers:['space','enter']},{case_sensitive:true},{profile_id:'x'}]){const unsupported=JSON.parse(JSON.stringify(canonicalSample));Object.assign(unsupported.entries[0],patch);assert.throws(()=>win.BGTV_DEMO.parseMacroDocument(unsupported));}
const legacy=win.BGTV_DEMO.parseMacroDocument({format:'bogotiengviet-macros',version:1,items:[{key:'dc',value:'địa chỉ',case:'stored',enabled:true}]});assert.equal(win.BGTV_DEMO.exportMacroDocument(legacy).format,'bogotiengviet.macros');ok('Unsupported macro semantics are rejected; legacy imports export canonical format');
const result={status:'passed-dom-model',checks:checks.length,results:checks,limits:['These checks use a minimal DOM model, not a real browser.','CSS layout, screenshot rendering, file import/download and browser-specific composition behavior still need manual browser QA.','No Windows IME, native code, SQLite engine, TTS API or installer was executed.']};
fs.writeFileSync(path.join(__dirname,'qa-results.json'),JSON.stringify(result,null,2));console.log(JSON.stringify(result,null,2));
