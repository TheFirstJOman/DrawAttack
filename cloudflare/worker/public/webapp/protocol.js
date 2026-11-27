// DrawAttack 1.4 protocol. Integers/lengths: big-endian. cpp3ds floats: native little-endian.
export const E={VERSION:0,SHUTDOWN:1,PLAYERS:2,JOIN:3,LEAVE:4,COLLISION:5,TEXT:6,DRAW_DATA:7,MOVE:8,ENDLINE:9,UNDO:10,CLEAR:11,WAIT:12,ROUND_START:13,WORD:14,WIN:15,FAIL:16,PASS:17,TIMEOUT:18,EMPTY:19,PING:20,SERVER_INFO:21,COLOR:22,RESERVED_23:23,RESERVED_24:24,SET_READY:25,HOST_START:26,READY_STATE:27,ROUND_COUNTDOWN:28,SPECTATE:29,HOST_STATUS:30};
const utf8=new TextEncoder(),utf8d=new TextDecoder();
export class Writer{
 constructor(){this.a=[]}
 u8(n){this.a.push(n&255);return this}
 u32(n){n=Number(n)>>>0;this.a.push(n>>>24&255,n>>>16&255,n>>>8&255,n&255);return this}
 i32(n){return this.u32(n)}
 f32(n){const b=new ArrayBuffer(4);new DataView(b).setFloat32(0,+n,true);return this.raw(new Uint8Array(b))}
 raw(v){for(const b of v)this.a.push(b);return this}
 str(s){const b=utf8.encode(String(s??""));this.u32(b.length).raw(b);return this}
 cppstr(s){const p=Array.from(String(s??""),c=>c.codePointAt(0));this.u32(p.length);for(const n of p)this.u32(n);return this}
 done(){return new Uint8Array(this.a)}
}
export class Reader{
 constructor(data){this.b=data instanceof Uint8Array?data:new Uint8Array(data);this.v=new DataView(this.b.buffer,this.b.byteOffset,this.b.byteLength);this.i=0}
 need(n){if(this.i+n>this.b.length)throw Error("Incomplete binary packet")}
 u8(){this.need(1);return this.v.getUint8(this.i++)}
 u32(){this.need(4);const n=this.v.getUint32(this.i,false);this.i+=4;return n}
 i32(){this.need(4);const n=this.v.getInt32(this.i,false);this.i+=4;return n}
 f32(){this.need(4);const n=this.v.getFloat32(this.i,true);this.i+=4;return n}
 raw(n){this.need(n);const x=this.b.slice(this.i,this.i+n);this.i+=n;return x}
 str(){return utf8d.decode(this.raw(this.u32()))}
 cppstr(){const n=this.u32();if(n>65536)throw Error("Text payload too large");const p=[];for(let i=0;i<n;i++){const cp=this.u32();if(cp>0x10ffff||(cp>=0xd800&&cp<=0xdfff))throw Error("Invalid Unicode code point");p.push(cp)}let s="";for(let i=0;i<p.length;i+=1024)s+=String.fromCodePoint(...p.slice(i,i+1024).map(n=>n<=0x10ffff?n:0xfffd));return s}
}
export const packet=(type,fn)=>{const w=new Writer().u8(type);fn?.(w);return w.done()};
export const versionPacket=()=>packet(E.VERSION,w=>w.str("1.4"));
export const joinPacket=name=>packet(E.JOIN,w=>w.str(name));
export const readyPacket=ready=>packet(E.SET_READY,w=>w.u8(ready?1:0));
export const guessPacket=(name,text)=>packet(E.TEXT,w=>w.str(name).cppstr(text));
export const pointPacket=(type,x,y)=>packet(type,w=>w.i32(Math.round(x)).i32(Math.round(y)));
export const colorPacket=rgb=>packet(E.COLOR,w=>w.u8(rgb[0]).u8(rgb[1]).u8(rgb[2]));
export const simplePacket=type=>packet(type);
export function decode(data){
 const r=new Reader(data),out=[];
 while(r.i<r.b.length){
  const e={type:r.u8()};
  switch(e.type){
   case E.VERSION:case E.SHUTDOWN:e.message=r.str();break;
   case E.SERVER_INFO:e.name=r.str();e.language=r.str();e.count=r.u32();e.max=r.u32();break;
   case E.PLAYERS:{const n=r.u8();e.players=[];for(let i=0;i<n;i++)e.players.push({name:r.str(),score:r.u32()});break}
   case E.JOIN:case E.LEAVE:case E.COLLISION:e.name=r.str();break;
   case E.TEXT:e.name=r.str();e.text=r.cppstr();break;
   case E.MOVE:case E.ENDLINE:e.x=r.i32();e.y=r.i32();break;
   case E.WAIT:e.value=r.f32();break;
   case E.ROUND_START:case E.WIN:e.player=r.str();e.time=r.f32();break;
   case E.SPECTATE:e.player=r.str();e.time=r.f32();break;
   case E.READY_STATE:e.name=r.str();e.ready=r.u8()!==0;e.readyCount=r.u8();break;
   case E.ROUND_COUNTDOWN:e.seconds=r.f32();break;
   case E.HOST_STATUS:e.isHost=r.u8()!==0;e.isGlobal=r.u8()!==0;break;
   case E.WORD:e.word=r.str();break;
   case E.COLOR:e.rgb=[r.u8(),r.u8(),r.u8()];break;
   case E.RESERVED_23:case E.RESERVED_24:r.str();r.raw(r.u32());break;
   case E.DRAW_DATA:case E.UNDO:case E.CLEAR:case E.FAIL:case E.PASS:case E.TIMEOUT:case E.PING:case E.EMPTY:break;
   default:throw Error("Unknown DrawAttack event "+e.type);
  }
  out.push(e);
 }
 return out;
}