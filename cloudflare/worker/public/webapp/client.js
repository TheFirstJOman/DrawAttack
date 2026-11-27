import {E,versionPacket,joinPacket,readyPacket,guessPacket,pointPacket,colorPacket,simplePacket,decode} from "./protocol.js";
import {resolveSocketEndpoint,joinButtonLabel} from "./connection.js";
const $=id=>document.getElementById(id);
const ui={soundToggle:$("soundToggle"),intro:$("intro"),game:$("game"),form:$("joinForm"),name:$("playerName"),url:$("socketUrl"),error:$("joinError"),dot:$("liveDot"),conn:$("connectionLabel"),room:$("roomCount"),pcount:$("playerCount"),plist:$("playerList"),feed:$("feed"),phase:$("phaseTitle"),role:$("roleBadge"),drawer:$("drawerLabel"),hint:$("roundHint"),word:$("wordReveal"),timer:$("timer"),tools:$("drawTools"),empty:$("canvasEmpty"),guessForm:$("guessForm"),guess:$("guessInput"),guessBtn:$("guessButton"),guessHelp:$("guessHelp"),board:$("board"),joinGlobal:$("joinGlobalButton"),createRoomForm:$("createRoomForm"),newRoomName:$("newRoomName"),newRoomVisibility:$("newRoomVisibility"),privateJoinForm:$("privateJoinForm"),privateRoomCode:$("privateRoomCode"),publicRoomList:$("publicRoomList"),refreshRooms:$("refreshRoomsButton"),joinLabel:$("joinButtonLabel"),roomInvite:$("roomInviteCard"),roomInviteCode:$("roomInviteCode"),copyInvite:$("copyInviteButton"),readyButton:$("readyButton"),roundControls:$("roundControls"),readyStatus:$("readyStatus"),startRoundButton:$("startRoundButton")};
const ctx=ui.board.getContext("2d",{alpha:false});
const s={ws:null,name:"",players:new Map(),role:"lobby",drawer:"",word:"",color:[32,37,54],strokes:[],active:null,down:false,lastSend:0,roundEnd:0,countdownEnd:0,clock:0,userClose:false,ready:false,readyCount:0,isHost:false,isGlobal:false,room:{id:"global",name:"PBJ DrawAttack Global",visibility:"global",wsPath:"/game"},globalSocketUrl:"wss://online.drawattack.programsbyjosh.ca/game",pendingInviteCode:""};
const audio={enabled:true,unlocked:false,music:null};
try{audio.enabled=localStorage.getItem("drawattack.audio")!=="off"}catch{}
function createAudioElement(src){if(typeof Audio!=="function")return null;return new Audio(src)}
function getMusic(){
 if(!audio.music){
  const music=createAudioElement("/webapp/audio/background.wav");
  if(!music)return null;
  music.loop=true;music.preload="auto";music.volume=.19;audio.music=music;
 }
 return audio.music;
}
function updateSoundToggle(){ui.soundToggle.textContent=audio.enabled?"SOUND ON":"SOUND OFF";if(typeof ui.soundToggle.setAttribute==="function")ui.soundToggle.setAttribute("aria-pressed",audio.enabled?"true":"false")}
function unlockAudio(){if(!audio.enabled)return;audio.unlocked=true;const music=getMusic();if(music?.paused)music.play().catch(()=>{})}
function playSfx(name,volume=.32){if(!audio.enabled||!audio.unlocked)return;const effect=createAudioElement("/webapp/audio/"+name+".wav");if(!effect)return;effect.volume=volume;effect.play().catch(()=>{})}
ui.soundToggle.addEventListener("click",()=>{audio.enabled=!audio.enabled;try{localStorage.setItem("drawattack.audio",audio.enabled?"on":"off")}catch{}if(audio.enabled){unlockAudio();playSfx("ui-click",.32)}else if(audio.music){audio.music.pause();audio.music.currentTime=0}updateSoundToggle()});
if(typeof document.addEventListener==="function")document.addEventListener("click",event=>{const button=event.target.closest?.("button");if(!button||button===ui.soundToggle)return;unlockAudio();playSfx("ui-click",.3)});
updateSoundToggle();
function white(){ctx.setTransform(1,0,0,1,0,0);ctx.fillStyle="#fff";ctx.fillRect(0,0,960,720);ctx.setTransform(3,0,0,3,0,0)}white();
const cssColor=c=>`rgb(${c.join(",")})`;
function strokeLine(st){if(!st?.points?.length)return;ctx.save();ctx.strokeStyle=ctx.fillStyle=cssColor(st.color);ctx.lineWidth=1.5;ctx.lineCap=ctx.lineJoin="round";const p=st.points;if(p.length===1){ctx.beginPath();ctx.arc(p[0].x,p[0].y,.85,0,Math.PI*2);ctx.fill()}else{ctx.beginPath();ctx.moveTo(p[0].x,p[0].y);for(let i=1;i<p.length;i++)ctx.lineTo(p[i].x,p[i].y);ctx.stroke()}ctx.restore()}
function redraw(){white();s.strokes.forEach(strokeLine)}
function addPoint(x,y){if(!s.active){s.active={points:[{x,y}],color:[...s.color]};s.strokes.push(s.active)}else s.active.points.push({x,y});strokeLine(s.active)}
function lineEnd(){s.active=null}
function clearBoard(){s.strokes=[];s.active=null;redraw()}
function undoBoard(){s.strokes.pop();s.active=null;redraw()}
function point(ev){const r=ui.board.getBoundingClientRect();return{x:Math.max(0,Math.min(320,(ev.clientX-r.left)/r.width*320)),y:Math.max(0,Math.min(240,(ev.clientY-r.top)/r.height*240))}}
function open(){return s.ws?.readyState===WebSocket.OPEN}
function send(b){if(!open())return false;s.ws.send(b);return true}
function feed(message,system=false){const el=document.createElement("div");el.className="feed-entry"+(system?" system":"");el.textContent=message;ui.feed.append(el);while(ui.feed.children.length>40)ui.feed.firstChild.remove();ui.feed.scrollTop=ui.feed.scrollHeight}
function chat(name,text){const el=document.createElement("div"),b=document.createElement("strong");el.className="feed-entry";b.textContent=name+": ";el.append(b,document.createTextNode(text));ui.feed.append(el);ui.feed.scrollTop=ui.feed.scrollHeight}
function connected(label,on){ui.conn.textContent=label;ui.dot.classList.toggle("live",!!on)}
function drawPlayers(){let n=s.players.size;s.readyCount=[...s.players.values()].filter(x=>x.ready).length;ui.pcount.textContent=ui.room.textContent=`${n} / 16`;ui.plist.replaceChildren();if(!n){const p=document.createElement("p");p.className="empty";p.textContent="No players yet.";ui.plist.append(p);return}for(const [name,x] of s.players){const row=document.createElement("div");row.className="player";const dot=document.createElement("i"),nm=document.createElement("strong"),score=document.createElement("small");dot.style.background=x.ready?"var(--gold)":"var(--teal)";nm.textContent=name+(name===s.name?" (you)":"");score.textContent=(x.score||0)+" PTS"+(x.ready?" · READY":"");row.append(dot,nm,score);ui.plist.append(row)}}
function phase(){
 const drawer=s.role==="draw",guesser=s.role==="guess",spectator=s.role==="spectate",waiting=s.role==="wait"||s.role==="lobby";
 ui.tools.classList.toggle("hidden",!drawer);ui.roundControls.classList.toggle("hidden",!(waiting||spectator));ui.guess.disabled=ui.guessBtn.disabled=!guesser;
 if(drawer){ui.phase.textContent="YOUR TURN TO DRAW";ui.role.textContent="ARTIST";ui.role.style.background="#ee6954";ui.drawer.textContent="You're sketching. Give them a clue.";ui.hint.textContent="Draw on the board. Keep it clever.";ui.guessHelp.textContent="The word is private to you. Don't type it in the feed."}
 else if(guesser){ui.phase.textContent="GUESS THE SKETCH";ui.role.textContent="GUESSER";ui.role.style.background="#398e88";ui.drawer.textContent=(s.drawer||"Someone")+" is drawing";ui.hint.textContent="Look close. Type your guess below.";ui.guessHelp.textContent="Send your best guess. Exact answers score."}
 else if(spectator){ui.phase.textContent="WATCHING THIS ROUND";ui.role.textContent="SPECTATOR";ui.role.style.background="#e2ae43";ui.drawer.textContent=(s.drawer||"A player")+" is drawing · you're watching";ui.hint.textContent="The drawing and guesses are live. Ready up for the next round.";ui.guessHelp.textContent="You're spectating. Your guesses won't be submitted this round."}
 else{ui.phase.textContent=s.role==="wait"?"LOBBY / READY UP":"ROOM LOBBY";ui.role.textContent="LOBBY";ui.role.style.background="#398e88";ui.drawer.textContent="Waiting for players to ready up";ui.hint.textContent=waiting?"Join the next round when you're ready.":"Connect to the room to join the game.";ui.guessHelp.textContent="Only players who ready up can join a round."}
 ui.word.textContent=drawer&&s.word?"YOUR WORD: "+s.word.toUpperCase():"";
 ui.readyButton.disabled=!open();ui.readyButton.textContent=s.ready?"CANCEL READY":"READY FOR NEXT ROUND";
 ui.startRoundButton.classList.toggle("hidden",s.isGlobal||!s.isHost||!waiting);
 ui.startRoundButton.disabled=!open()||s.readyCount<2||!waiting;
 ui.readyStatus.textContent=s.isGlobal?"Global starts automatically when at least two players are ready.":(s.isHost?"You're the room host. Start when two or more players are ready.":"The room host starts when two or more players are ready.");
 ui.empty.classList.toggle("hidden",s.strokes.length>0)
}
function renderTimer(){const deadline=s.countdownEnd||s.roundEnd;if(!deadline){ui.timer.textContent="--:--";return}let n=Math.max(0,Math.ceil((deadline-Date.now())/1000));ui.timer.textContent=String(Math.floor(n/60)).padStart(2,"0")+":"+String(n%60).padStart(2,"0");if(!n){clearInterval(s.clock);s.clock=0}}
function stopTimer(){clearInterval(s.clock);s.clock=0;s.roundEnd=0;s.countdownEnd=0;renderTimer()}
function startTimer(seconds){stopTimer();s.roundEnd=Date.now()+Math.max(0,seconds)*1000;renderTimer();s.clock=setInterval(renderTimer,250)}
function startCountdown(seconds){stopTimer();s.countdownEnd=seconds>0?Date.now()+seconds*1000:0;renderTimer();if(s.countdownEnd)s.clock=setInterval(renderTimer,250)}
function resetRound(){s.word="";s.drawer="";s.down=false;s.active=null;stopTimer();clearBoard()}
function finishRoundUi(){stopTimer();s.role="wait";s.word="";s.drawer="";s.down=false;s.active=null;ui.guess.value="";clearBoard();phase()}
function selectorBusy(busy){s.connecting=busy;[ui.joinGlobal,ui.form.querySelector("button"),ui.privateJoinForm.querySelector("button"),ui.createRoomForm.querySelector("button")].forEach(button=>{if(button)button.disabled=busy});ui.publicRoomList.querySelectorAll("button").forEach(button=>{button.disabled=busy})}
function showSelectorError(message){ui.error.textContent=message||""}
function leave(reason="Left room"){s.userClose=true;if(s.ws&&s.ws.readyState<WebSocket.CLOSING)s.ws.close(1000,reason);s.ws=null;clearInterval(s.clock);connected("NOT CONNECTED",false);ui.intro.classList.remove("hidden");ui.game.classList.add("hidden");selectorBusy(false);s.pendingInviteCode="";ui.roomInvite.classList.add("hidden");s.players.clear();s.ready=false;s.readyCount=0;s.isHost=false;s.isGlobal=false;s.role="lobby";resetRound();drawPlayers();phase()}
function event(e,snapshot){
 switch(e.type){
  case E.SHUTDOWN:feed("Server closed the session: "+e.message,true);leave("Server shutdown");break;
  case E.SERVER_INFO:feed(`${e.name} · ${e.count}/${e.max} players`,true);break;
  case E.PLAYERS:s.players=new Map(e.players.map(p=>[p.name,{score:p.score,ready:false}]));drawPlayers();break;
  case E.JOIN:if(!s.players.has(e.name))s.players.set(e.name,{score:0,ready:false});drawPlayers();feed(e.name+" joined the room.",true);break;
  case E.LEAVE:s.players.delete(e.name);drawPlayers();feed(e.name+" left the room.",true);break;
  case E.COLLISION:feed(`Name "${e.name}" is already in use. Choose another and rejoin.`,true);showSelectorError("That name is already taken.");leave("Name collision");break;
  case E.TEXT:chat(e.name,e.text);break;
  case E.DRAW_DATA:clearBoard();break;
  case E.MOVE:if(s.role!=="draw"||snapshot)addPoint(e.x,e.y);break;
  case E.ENDLINE:if(s.role!=="draw"||snapshot){lineEnd();if(!snapshot)playSfx("draw-tick",.23)}break;
  case E.UNDO:if(s.role!=="draw"||snapshot)undoBoard();break;
  case E.CLEAR:if(s.role!=="draw"||snapshot)clearBoard();break;
  case E.COLOR:s.color=e.rgb;break;
  case E.WAIT:if(s.role!=="spectate"){s.role="wait";s.word=""}feed("Waiting for at least "+Math.max(2,Math.floor(e.value))+" Ready players.",true);phase();break;
  case E.READY_STATE:{const p=s.players.get(e.name)||{score:0,ready:false};p.ready=e.ready;s.players.set(e.name,p);s.readyCount=e.readyCount;if(e.name===s.name)s.ready=e.ready;drawPlayers();feed(e.name+(e.ready?" is ready for the next round.":" is no longer ready."),true);phase();break}
  case E.HOST_STATUS:s.isHost=e.isHost;s.isGlobal=e.isGlobal;phase();break;
  case E.ROUND_COUNTDOWN:{const wasInRound=s.role==="draw"||s.role==="guess"||s.role==="spectate";startCountdown(e.seconds);if(e.seconds>0){if(s.role!=="spectate")s.role="wait";feed("Global round starting in "+Math.ceil(e.seconds)+" seconds…",true)}else if(wasInRound){finishRoundUi();feed("Round ended. Waiting for players to ready up.",true)}phase();break}
  case E.ROUND_START:playSfx("round-chime",.42);resetRound();s.drawer=e.player;s.ready=false;s.role=e.player===s.name?"draw":"guess";startTimer(e.time);feed(e.player+" is drawing this round.",true);phase();break;
  case E.SPECTATE:s.drawer=e.player;s.word="";s.role="spectate";startTimer(e.time);feed("You're watching "+e.player+" draw. Get ready for the next round!",true);phase();break;
  case E.WORD:s.word=e.word;phase();break;
  case E.WIN:{playSfx("round-chime",.42);feed(e.player+" guessed it! The answer was "+(s.word||"revealed")+".",true);for(const name of new Set([e.player,s.drawer])){const player=s.players.get(name);if(player)player.score=(player.score||0)+1}drawPlayers();finishRoundUi();break}
  case E.FAIL:feed("Time's up. The word was "+(s.word||"not revealed")+".",true);finishRoundUi();break;
  case E.PASS:feed((s.drawer||"The artist")+" passed. The word was "+(s.word||"not revealed")+".",true);finishRoundUi();break;
  case E.TIMEOUT:feed("The round ended. The word was "+(s.word||"not revealed")+".",true);finishRoundUi();break;
  case E.PING:send(simplePacket(E.PING));break;
 }
}
function onMessage(data){try{const es=decode(data),snapshot=es.some(e=>e.type===E.DRAW_DATA);for(const e of es)event(e,snapshot);drawPlayers();phase()}catch(err){console.error(err);feed("Packet error: "+err.message,true)}}
function connect(name,url,roomInfo){
 unlockAudio();
 const endpoint=resolveSocketEndpoint(url),u=endpoint.url;
 if(!name||name.length>18)throw Error("Player name must be 1–18 characters.");
 roomInfo=roomInfo||endpoint.room||{id:"custom",name:"Custom WebSocket server",visibility:"custom",wsPath:u.pathname};
 s.name=name;s.userClose=false;s.room=roomInfo;s.ready=false;s.readyCount=0;s.isHost=false;s.isGlobal=roomInfo.id==="global"||roomInfo.visibility==="global"||endpoint.kind==="pbj-global";s.players.clear();resetRound();showSelectorError("");
 const previous=s.ws,ws=new WebSocket(u);ws.binaryType="arraybuffer";s.ws=ws;
 if(previous&&previous.readyState<WebSocket.CLOSING)previous.close(1000,"Replacing connection");
 selectorBusy(true);connected("CONNECTING",false);
 ws.addEventListener("open",()=>{
  if(s.ws!==ws)return;
  connected("CONNECTED · JOINING",true);ui.intro.classList.add("hidden");ui.game.classList.remove("hidden");
  feed("Connected to "+roomInfo.name+" via "+u.host+". Joining as "+name+"…",true);ws.send(versionPacket());
  setTimeout(()=>{if(s.ws===ws&&ws.readyState===WebSocket.OPEN){ws.send(joinPacket(name));connected("CONNECTED · IN ROOM",true)}},180);phase();
 });
 ws.addEventListener("message",e=>{if(typeof e.data==="string"){feed("Unexpected text response: "+e.data,true);return}onMessage(e.data)});
 ws.addEventListener("error",()=>{showSelectorError("WebSocket connection failed. Check the address and try again.");feed("WebSocket error.",true)});
 ws.addEventListener("close",e=>{
  if(s.ws!==ws)return;
  s.ws=null;clearInterval(s.clock);connected("DISCONNECTED",false);selectorBusy(false);ui.intro.classList.remove("hidden");ui.game.classList.add("hidden");s.role="lobby";phase();
  if(!s.userClose)showSelectorError(e.reason||`Connection closed (${e.code}).`);
 });
}
function connectFromSelector(url,roomInfo){
 s.pendingInviteCode="";ui.roomInvite.classList.add("hidden");
 try{connect(ui.name.value.trim(),url,roomInfo)}catch(err){selectorBusy(false);showSelectorError(err.message)}
}
ui.joinGlobal.addEventListener("click",()=>connectFromSelector(s.globalSocketUrl));
ui.readyButton.addEventListener("click",()=>{if(!open())return;send(readyPacket(!s.ready));ui.readyButton.disabled=true});
ui.startRoundButton.addEventListener("click",()=>{if(!open()||!s.isHost||s.isGlobal||s.readyCount<2)return;send(simplePacket(E.HOST_START));ui.startRoundButton.disabled=true;feed("Starting the round…",true)});
ui.form.addEventListener("submit",e=>{e.preventDefault();connectFromSelector(ui.url.value.trim())});
$("leaveButton").addEventListener("click",()=>leave());
async function roomApi(path,options={}){
 const response=await fetch(path,{...options,headers:{"Content-Type":"application/json",...(options.headers||{})}});
 let data;try{data=await response.json()}catch{throw Error("The room service returned an unreadable response.")}
 if(!response.ok)throw Error(data.error||("Room service error "+response.status));
 return data;
}
function roomSocketUrl(path){const u=new URL(path,location.origin);u.protocol=location.protocol==="https:"?"wss:":"ws:";return u.toString()}
function connectRoom(path,room,inviteCode=""){
 showSelectorError("");s.pendingInviteCode=inviteCode;ui.roomInvite.classList.toggle("hidden",!inviteCode);ui.roomInviteCode.textContent=inviteCode;
 try{connect(ui.name.value.trim(),roomSocketUrl(path),room)}catch(err){selectorBusy(false);showSelectorError("Could not join room: "+err.message)}
}
async function loadPublicRooms(){
 ui.publicRoomList.replaceChildren();const loading=document.createElement("p");loading.className="empty";loading.textContent="Loading public rooms…";ui.publicRoomList.append(loading);
 try{
  const data=await roomApi("/api/rooms");ui.publicRoomList.replaceChildren();
  const rooms=(data.rooms||[]).filter(room=>!room.isGlobal);
  if(!rooms.length){const p=document.createElement("p");p.className="empty";p.textContent="No public rooms yet. Create one!";ui.publicRoomList.append(p);return}
  for(const room of rooms){const row=document.createElement("div");row.className="public-room";const detail=document.createElement("div"),name=document.createElement("strong"),meta=document.createElement("small"),join=document.createElement("button");name.textContent=room.name;meta.textContent=(room.playerCount||0)+" / "+(room.maxPlayers||16)+" players · PUBLIC";join.type="button";join.textContent="JOIN";join.disabled=!!s.connecting;join.addEventListener("click",()=>connectRoom(room.wsPath,{id:room.id,name:room.name,visibility:"public",wsPath:room.wsPath}));detail.append(name,meta);row.append(detail,join);ui.publicRoomList.append(row)}
 }catch(err){ui.publicRoomList.replaceChildren();const p=document.createElement("p");p.className="empty";p.textContent=err.message;ui.publicRoomList.append(p)}
}
ui.refreshRooms.addEventListener("click",loadPublicRooms);
ui.createRoomForm.addEventListener("submit",async e=>{
 e.preventDefault();showSelectorError("");const button=ui.createRoomForm.querySelector("button[type=submit]");selectorBusy(true);
 try{
  const data=await roomApi("/api/rooms",{method:"POST",body:JSON.stringify({name:ui.newRoomName.value.trim(),visibility:ui.newRoomVisibility.value})});
  feed("Created "+data.room.visibility+" room: "+data.room.name+(data.joinCode?" · PRIVATE CODE "+data.joinCode:""),true);
  connectRoom(data.wsPath,{...data.room,wsPath:data.wsPath},data.joinCode||"");
 }catch(err){showSelectorError(err.message);selectorBusy(false)}
});
ui.privateJoinForm.addEventListener("submit",async e=>{
 e.preventDefault();showSelectorError("");const code=ui.privateRoomCode.value.trim();if(!/^\d{4}$/.test(code)){ui.privateRoomCode.setCustomValidity("Enter exactly four digits.");ui.privateRoomCode.reportValidity();return}ui.privateRoomCode.setCustomValidity("");
 selectorBusy(true);
 try{const data=await roomApi("/api/rooms/join",{method:"POST",body:JSON.stringify({code})});connectRoom(data.wsPath,{...data.room,wsPath:data.wsPath})}catch(err){showSelectorError(err.message);selectorBusy(false)}
});
ui.privateRoomCode.addEventListener("input",()=>{ui.privateRoomCode.value=ui.privateRoomCode.value.replace(/\D/g,"").slice(0,4);ui.privateRoomCode.setCustomValidity("")});
ui.copyInvite.addEventListener("click",async()=>{try{await navigator.clipboard.writeText(s.pendingInviteCode);ui.copyInvite.textContent="COPIED"}catch{ui.copyInvite.textContent="SELECT THE CODE ABOVE"}});
ui.guessForm.addEventListener("submit",e=>{e.preventDefault();const text=ui.guess.value.trim();if(!text||s.role!=="guess")return;if(send(guessPacket(s.name,text))){feed("You guessed: "+text);ui.guess.value=""}});
function startDraw(e){if(s.role!=="draw"||!open())return;e.preventDefault();ui.board.setPointerCapture?.(e.pointerId);s.down=true;let p=point(e);s.active=null;addPoint(p.x,p.y);send(pointPacket(E.MOVE,p.x,p.y));s.lastSend=performance.now()}
function moveDraw(e){if(!s.down||s.role!=="draw"||!open())return;e.preventDefault();let p=point(e);addPoint(p.x,p.y);let now=performance.now();if(now-s.lastSend>32){send(pointPacket(E.MOVE,p.x,p.y));s.lastSend=now}}
function endDraw(e){if(!s.down)return;e.preventDefault();s.down=false;let p=point(e);if(s.role==="draw"&&open()){send(pointPacket(E.ENDLINE,p.x,p.y));playSfx("draw-tick",.23)}lineEnd()}
ui.board.addEventListener("pointerdown",startDraw);ui.board.addEventListener("pointermove",moveDraw);ui.board.addEventListener("pointerup",endDraw);ui.board.addEventListener("pointercancel",endDraw);ui.board.addEventListener("contextmenu",e=>e.preventDefault());
$("undoButton").addEventListener("click",()=>{if(s.role==="draw"){send(simplePacket(E.UNDO));undoBoard()}});
$("clearButton").addEventListener("click",()=>{if(s.role==="draw"){send(simplePacket(E.CLEAR));clearBoard()}});
$("passButton").addEventListener("click",()=>{if(s.role==="draw")send(simplePacket(E.PASS))});
$("palette").addEventListener("click",e=>{const b=e.target.closest(".swatch");if(!b||s.role!=="draw")return;const h=b.dataset.color;s.color=[1,3,5].map(i=>parseInt(h.slice(i,i+2),16));document.querySelectorAll(".swatch").forEach(x=>x.classList.toggle("selected",x===b));send(colorPacket(s.color))});
window.addEventListener("beforeunload",()=>{if(s.ws&&s.ws.readyState<WebSocket.CLOSING)s.ws.close()});
drawPlayers();phase();renderTimer();loadPublicRooms();ui.url.addEventListener("input",()=>{ui.joinLabel.textContent=joinButtonLabel(ui.url.value)});
