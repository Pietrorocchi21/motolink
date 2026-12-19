const assert=require("node:assert/strict"), fs=require("node:fs"), vm=require("node:vm");
class Element {
  constructor(){this.dataset={}; this.attrs={};this.style={};this.children=[];this.parts=new Map();this.events={};this.value=180}
  appendChild(v){this.children.push(v)}
  get firstElementChild(){return this.children[0]}
  cloneNode(){return new Element()}
  querySelector(k){if(!this.parts.has(k))this.parts.set(k,new Element());return this.parts.get(k)}
  setAttribute(n,v){this.attrs[n]=v}
  getAttribute(n){return this.attrs[n]}
  addEventListener(n,f){this.events[n]=f}
  dispatchEvent(e){this.events[e.type]({target:this})}
  click(){this.dispatchEvent({type:"click"})}
}
const el={}; for(const id of ["arrow","map","faces","face","value","remaining"])el[id]=new Element();
el.face.content={firstElementChild:new Element()};
const context={document:{body:new Element(),getElementById:id=>el[id]},URLSearchParams, location:{search:"?test"},Event:class {constructor(type){this.type=type}}};
const code=fs.readFileSync(process.argv[2],"utf8").match(/<script>([\s\S]+)<\/script>/)[1];
vm.runInNewContext(code,context);
assert.equal(context.document.body.dataset.navTest,"ok");
assert.equal(el.arrow.attrs["aria-pressed"],true);
assert.equal(el.map.attrs["aria-pressed"],false);
console.log("PASS: view toggle and distance-driven arc, including 0/40/73/100%");
