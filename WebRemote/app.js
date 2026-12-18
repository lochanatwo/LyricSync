(() => {
  'use strict';
  const $ = id => document.getElementById(id);
  const screen = $('screen'), lyrics = $('lyrics'), settings = $('settings');
  const isIOS=/iPhone|iPad|iPod/i.test(navigator.userAgent)||(navigator.platform==='MacIntel'&&navigator.maxTouchPoints>1);
  const isStandalone=window.matchMedia('(display-mode: standalone)').matches||navigator.standalone===true;
  if(isStandalone)document.documentElement.classList.add('standalone');
  const roles = ['Main Singer','Backup Singer','Main Guitar','Rythm Guitar','Drummer','Percussionist','Bass','Keys'];
  const keyNames = ['C','C#','D','D#','E','F','F#','G','G#','A','A#','B'];
  const {pitchForKey,transposeBetween,transposeChordLine}=window.VocLyricsKeyLogic;
  const key = 'voclyrics.remote.v2';
  const defaults = {proportional:true, showChords:true, clock:false, theme:'auto', nudge:0, transpose:0, zoomPercent:100, zoomRatio:1, pillPosition:'center', role:'', targetKeys:{}, sourceKeys:{}};
  let prefs = {...defaults};
  try { prefs = {...defaults, ...JSON.parse(localStorage.getItem(key) || '{}')}; } catch (_) {}
  prefs.transpose = Number.isInteger(prefs.transpose) ? Math.max(-12, Math.min(12, prefs.transpose)) : 0;
  const storedZoom=Number(prefs.zoomRatio);
  prefs.zoomRatio=Number.isFinite(storedZoom)?Math.max(.6,Math.min(1,storedZoom)):
    (Number.isFinite(Number(prefs.zoomPercent))?Math.max(.6,Math.min(1,Number(prefs.zoomPercent)/100)):1);
  prefs.zoomPercent=Math.round(prefs.zoomRatio*100);
  prefs.showChords=prefs.showChords!==false;
  if(!['auto','dark','light'].includes(prefs.theme))prefs.theme='auto';
  if(!['center','right','left'].includes(prefs.pillPosition))prefs.pillPosition='center';
  if(!prefs.targetKeys||typeof prefs.targetKeys!=='object'||Array.isArray(prefs.targetKeys))prefs.targetKeys={};
  if(!prefs.sourceKeys||typeof prefs.sourceKeys!=='object'||Array.isArray(prefs.sourceKeys))prefs.sourceKeys={};
  if (!roles.includes(prefs.role)) prefs.role = '';
  let socket, state = null, rows = [], renderedLyrics = null, renderedSongId = '', originalKeyPitch = -1, reportedKeyPitch = -1, hostOffset = 0, retry = 0, wakeLock = null, clientId = 0, pointerY = null, dragAccumulator = 0, dragging = false, lastActive = -2, lastRenderedActive = -1, renderSequence = 0, polling = false, pinchStartDistance = 0, pinchStartZoom = 1, pendingScrollLine = null, pingSamples = [];
  const save = () => { try { localStorage.setItem(key, JSON.stringify(prefs)); } catch (_) {} };
  const parse = source => source.split(/\r?\n/).map(line => {
    const m = line.match(/^\[(\d+):(\d{1,2})(?:[.,](\d{1,3}))?\](.*)$/);
    const time=m?Number(m[1])*60+Number(m[2])+Number(('0.'+(m[3]||'0')).slice(0,5)):-1;
    const text=m?m[4]:line;
    const keyLine=text.match(/^\s*key\s*[-:]\s*([A-G])([#b♯♭]?)(?:\s*(?:\||\()?\s*transposed by:\s*[+-]?\d+\s*\)?)?\s*$/i);
    if(keyLine)return {time,text,section:false,key:true,keyPitch:pitchForKey(keyLine[1],keyLine[2])};
    if(m)return {time,text,section:false};
    const section = text.match(/^\[([^\]]+)\]$/);
    return {time:-1,text:section?section[1]:text,section:!!section,blank:!text.trim()};
  });
  const roleOptions = roles.map(role => `<option value="${role}">${role}</option>`).join('');
  $('role').innerHTML = roleOptions;
  $('role-first').innerHTML = `<option value="" disabled selected>Select your role</option>${roleOptions}`;
  $('target-key').innerHTML=keyNames.map((name,index)=>`<option value="${index}">${name}</option>`).join('');
  $('source-key-choice').innerHTML='<option value="auto">File</option>'+keyNames.map((name,index)=>`<option value="${index}">${name}</option>`).join('');
  const identify = () => { if (socket && socket.readyState === WebSocket.OPEN) socket.send(JSON.stringify({type:'hello',name:prefs.role||'Viewer'})); };
  const chooseRole = role => { if (!roles.includes(role)) return; prefs.role=role; save(); applyPreferences(); $('role-setup').classList.add('hidden'); identify(); };
  const applyPreferences = () => {
    $('proportional').checked=prefs.proportional; $('show-chords').checked=prefs.showChords!==false;
    $('show-clock').checked=prefs.clock; $('clock').style.display=prefs.clock?'':'none';
    $('theme').value=prefs.theme; $('text-size').value=String(prefs.zoomPercent);
    $('pill-position').value=prefs.pillPosition;
    $('nudge-value').textContent=`${prefs.nudge} ms`; $('transpose-status').textContent=`TRANSPOSED BY: ${prefs.transpose}`;
    $('role').value=prefs.role; $('role-badge').textContent=(prefs.role||'Choose role').toUpperCase();
    $('zoom-value').textContent=`${prefs.zoomPercent}%`;
    screen.classList.toggle('fit-text',prefs.proportional); screen.classList.toggle('hide-chords',prefs.showChords===false);
    screen.classList.toggle('theme-dark',prefs.theme==='dark'); screen.classList.toggle('theme-light',prefs.theme==='light');
    screen.classList.toggle('pill-right',prefs.pillPosition==='right'); screen.classList.toggle('pill-left',prefs.pillPosition==='left');
    screen.classList.toggle('pill-center',prefs.pillPosition==='center');
  };
  const songPreferenceKey=()=>state&&state.songId?state.songId:(state&&state.title?`title:${state.title}`:'current');
  const visibleRowCount=()=>Math.max(12,Math.min(18,Math.round(15/prefs.zoomRatio)));
  const songTrigger=$('song-trigger'), songPopover=$('song-popover'), songBackdrop=$('song-backdrop'), songSearch=$('song-search'), songList=$('song-list'), songAnnouncer=$('song-announcer');
  let songOpen=false, songHighlight=0, songIdleTimer=0, songEntriesCache=[], songEntriesKey='';
  const songEntries=()=>{
    const title=(state&&state.title)||'LiveLyrics'; const entries=[{title:String(title),meta:state&&state.songKey>=0?`Key ${keyNames[state.songKey]}`:'Current',current:true}];
    const next=state&&typeof state.next==='string'?state.next.trim():'';
    if(next&&next!==title)entries.push({title:next,meta:'Up next',current:false});
    return entries;
  };
  const filteredSongs=()=>{const query=(songSearch?.value||'').trim().toLocaleLowerCase();return songEntriesCache.filter(entry=>!query||entry.title.toLocaleLowerCase().includes(query));};
  const renderSongList=()=>{
    if(!songList)return; const entries=filteredSongs(); songHighlight=Math.max(0,Math.min(songHighlight,Math.max(0,entries.length-1))); songList.replaceChildren();
    if(!entries.length){const empty=document.createElement('div');empty.className='song-empty';empty.textContent='No songs found';songList.appendChild(empty);return;}
    entries.forEach((entry,index)=>{
      const row=document.createElement('button');row.type='button';row.className=`song-row${entry.current?' current':''}${index===songHighlight?' highlight':''}`;row.id=`song-option-${index}`;row.setAttribute('role','option');row.setAttribute('aria-selected',index===songHighlight?'true':'false');
      const chip=document.createElement('span');chip.className='song-chip';chip.textContent=String(index+1);row.appendChild(chip);
      const title=document.createElement('span');title.className='song-row-title';title.textContent=entry.title;row.appendChild(title);
      const meta=document.createElement('span');meta.className='song-row-meta';meta.textContent=entry.meta;row.appendChild(meta);
      if(entry.current){const now=document.createElement('span');now.className='song-now';now.setAttribute('aria-label','Now playing');for(let i=0;i<3;i+=1){const bar=document.createElement('i');now.appendChild(bar);}row.appendChild(now);}
      row.addEventListener('click',()=>selectSong(index)); songList.appendChild(row);
    });
    songList.setAttribute('aria-activedescendant',`song-option-${songHighlight}`);
    const active=songList.children[songHighlight];if(active)active.scrollIntoView({block:'center',behavior:'auto'});
  };
  const announceSong=title=>{if(songAnnouncer)songAnnouncer.textContent=`Selected ${title}`;};
  const computeStageLift=(lineRect,popRect,stageRect)=>{
    if(!lineRect||!popRect||!stageRect)return {translateY:0,scale:1};
    const gap=12, overlap=lineRect.bottom+gap-popRect.top;
    if(overlap<=0)return {translateY:0,scale:1};
    const maxLift=Math.max(0,lineRect.top-stageRect.top-gap);
    return {translateY:-Math.min(overlap,maxLift),scale:1};
  };
  const updateStageLift=()=>{
    const stage=document.querySelector('.stage');if(!stage)return;
    if(!songOpen){stage.style.removeProperty('transform');return;}
    const line=document.querySelector('.lyric-block:first-child'),lineRect=line?.getBoundingClientRect(),popRect=songPopover?.getBoundingClientRect(),stageRect=stage.getBoundingClientRect();
    const lift=computeStageLift(lineRect,popRect,stageRect);stage.style.transform=`translate3d(0,${lift.translateY}px,0) scale(${lift.scale})`;
  };
  const setSongIdle=()=>{songTrigger?.classList.remove('idle');window.clearTimeout(songIdleTimer);songIdleTimer=window.setTimeout(()=>{if(!songOpen)songTrigger?.classList.add('idle');},3000);};
  const openSongs=()=>{
    if(songOpen)return; songOpen=true;songEntriesCache=songEntries();songHighlight=Math.max(0,songEntriesCache.findIndex(entry=>entry.current));songTrigger.classList.add('open');songTrigger.setAttribute('aria-expanded','true');songBackdrop.classList.remove('hidden');songPopover.classList.remove('hidden');requestAnimationFrame(()=>{songPopover.classList.add('open');renderSongList();updateStageLift();if(!isIOS)songSearch.focus();});screen.classList.add('popover-open');setSongIdle();
  };
  const closeSongs=({restoreFocus=true}={})=>{
    if(!songOpen)return;songOpen=false;songTrigger.classList.remove('open');songTrigger.setAttribute('aria-expanded','false');songPopover.classList.remove('open');songBackdrop.classList.add('hidden');screen.classList.remove('popover-open');document.querySelector('.stage')?.style.removeProperty('transform');if(restoreFocus)songTrigger.focus();setSongIdle();
    window.setTimeout(()=>{if(!songOpen)songPopover.classList.add('hidden');},180);
  };
  const selectSong=index=>{const entries=filteredSongs(),entry=entries[index];if(!entry)return;announceSong(entry.title);if(entry.current){closeSongs();return;}announceSong(`${entry.title} is shown as next; song selection is host-controlled`);closeSongs();};
  const moveSongHighlight=delta=>{const entries=filteredSongs();if(!entries.length)return;songHighlight=(songHighlight+delta+entries.length)%entries.length;renderSongList();};
  const syncKeyControls=()=>{
    const preferenceKey=songPreferenceKey();
    const sourceChoice=$('source-key-choice');
    const sourceOverride=Number(prefs.sourceKeys[preferenceKey]);
    const hasSourceOverride=Object.prototype.hasOwnProperty.call(prefs.sourceKeys,preferenceKey)&&Number.isInteger(sourceOverride)&&sourceOverride>=0&&sourceOverride<12;
    originalKeyPitch=hasSourceOverride?sourceOverride:reportedKeyPitch;
    sourceChoice.value=hasSourceOverride?String(sourceOverride):'auto';
    const select=$('target-key'),source=$('source-key');
    if(originalKeyPitch<0){select.disabled=true;select.value='';source.textContent='Choose source key';prefs.transpose=0;applyPreferences();return;}
    select.disabled=false;source.textContent=`Key- ${keyNames[originalKeyPitch]}`;
    const remembered=Object.prototype.hasOwnProperty.call(prefs.targetKeys,preferenceKey);
    let target=remembered?Number(prefs.targetKeys[preferenceKey]):originalKeyPitch;
    if(!Number.isInteger(target)||target<0||target>11)target=originalKeyPitch;
    if(!remembered){prefs.targetKeys[preferenceKey]=target;save();}
    prefs.transpose=transposeBetween(originalKeyPitch,target);select.value=String(target);applyPreferences();
  };
  const refreshChords=()=>{renderSequence+=1;lyrics.replaceChildren();lastRenderedActive=-1;lastActive=-2;};
  const position = () => !state ? 0 : state.position + (state.playing ? Math.max(0,performance.now()+hostOffset+prefs.nudge-state.hostMs)/1000 : 0);
  const canControlScroll = () => !!state&&!state.transportSynced;
  const isChordOnly = text => {
    const tokens=text.trim().split(/\s+/).filter(Boolean); if(!tokens.length)return false;
    let chords=0;
    const valid=tokens.every(token=>{
      const cleaned=token.replace(/^[|:]+|[|:]+$/g,'');
      if(!cleaned)return true;
      const chord=/^[A-G](?:#|b)?(?:m|maj|min|sus|dim|aug|add)?\d*(?:[+\-()]|\/[A-G](?:#|b)?)*$/i.test(cleaned);
      if(chord)chords+=1;
      return chord;
    });
    return valid&&chords>0;
  };
  const isDivider = text => /^\s*[-_=—–]{3,}\s*$/.test(text);
  const lyricBlocks = () => {
    const result=[]; let section='';
    for(let index=0;index<rows.length;index+=1){
      if(rows[index].section){section=rows[index].text;continue;}
      if(rows[index].key)continue;
      if(isDivider(rows[index].text))continue;
      if(isChordOnly(rows[index].text)&&index+1<rows.length&&!rows[index+1].section){
        result.push({index,chord:rows[index].text,text:rows[index+1].text,section}); index+=1;
      }else result.push({index,chord:'',text:rows[index].text,section});
    }
    return result;
  };
  const appendBlock = (parent,block) => {
    const wrapper=document.createElement('div'); wrapper.className='lyric-block';
    const chord=document.createElement('div'); chord.className='chord-row'; chord.textContent=block.chord?transposeChordLine(block.chord,prefs.transpose):'\u00a0';
    const text=document.createElement('div'); text.className='lyric-row'; text.textContent=block.text;
    wrapper.append(chord,text); parent.appendChild(wrapper);
  };
  const fitSheet = () => {
    const card=document.querySelector('.now-card'); if(!card)return;
    const lines=[...lyrics.querySelectorAll('.chord-row,.lyric-row')]; if(!lines.length)return;
    const width=Math.max(160,lyrics.clientWidth-(window.innerWidth<=760?36:12));
    const height=Math.max(120,lyrics.clientHeight);
    const longest=Math.max(8,...lines.map(line=>Math.max(1,line.textContent.length)));
    // Fit the full frame first, then apply the user's ratio. The 14px floor
    // keeps small phones readable while wrapping keeps every row visible.
    const widthFit=width/(longest*.61);
    const heightFit=height/(visibleRowCount()*2.02);
    const maxFit=Math.max(14,Math.min(46,widthFit,heightFit));
    const size=Math.max(14,Math.min(maxFit,maxFit*prefs.zoomRatio));
    lyrics.style.fontSize=`${Math.round(size*10)/10}px`;
  };
  const renderRows = active => {
    const blocks=lyricBlocks(); if (!blocks.length) return;
    let start=blocks.findIndex(block=>block.index>=active); if(start<0) start=Math.max(0,blocks.length-1);
    if(start>0&&blocks[start].index>active)start-=1;
    $('section-label').textContent=(blocks[start].section||'SONG').toUpperCase();
    const frame=document.createElement('div');frame.className='sheet-frame';
    const shown=visibleRowCount();
    frame.style.setProperty('--visible-rows',String(shown));
    blocks.slice(start,start+shown).forEach(block=>appendBlock(frame,block));
    const oldFrames=[...lyrics.querySelectorAll('.sheet-frame')];
    oldFrames.slice(0,-1).forEach(old=>old.remove());
    const old=oldFrames.length?oldFrames[oldFrames.length-1]:null,direction=lastRenderedActive<0||active>=lastRenderedActive?1:-1;
    lastRenderedActive=active;
    if(!old){lyrics.replaceChildren(frame);requestAnimationFrame(fitSheet);return;}
    const sequence=++renderSequence;
    frame.classList.add(direction>0?'enter-below':'enter-above');lyrics.appendChild(frame);
    requestAnimationFrame(()=>requestAnimationFrame(()=>{old.classList.add(direction>0?'exit-up':'exit-down');frame.classList.add('slide-centre');fitSheet();}));
    setTimeout(()=>{if(sequence!==renderSequence)return;old.remove();frame.className='sheet-frame';fitSheet();},440);
  };
  const draw = () => {
    if(state){
      let active=-1,best=-1; rows.forEach((r,i)=>{if(!r.section&&r.time>=0&&r.time<=position()&&r.time>=best){active=i;best=r.time;}});
      if(Number.isInteger(state.activeLine)&&state.activeLine>=0) active=Math.min(state.activeLine,Math.max(0,rows.length-1));
      if(Number.isInteger(state.scrollLine)&&state.scrollLine>=0) active=Math.min(state.scrollLine,Math.max(0,rows.length-1));
      if(active<0) active=rows.findIndex(r=>!r.section);
      $('song').textContent=state.title||'LiveLyrics';
      $('song-trigger-title').textContent=state.title||'LiveLyrics';
      const currentEntries=songEntries();$('song-count').textContent=`${Math.max(1,currentEntries.findIndex(entry=>entry.current)+1)}/${currentEntries.length}`;
      const currentEntriesKey=currentEntries.map(entry=>`${entry.title}|${entry.meta}`).join('\u0001');
      if(songOpen&&currentEntriesKey!==songEntriesKey){songEntriesCache=currentEntries;songEntriesKey=currentEntriesKey;renderSongList();}
      $('footer').querySelector('span').textContent=state.transportSynced
        ? `DAW SYNC · ${state.tempoBpm>0?`${state.tempoBpm} BPM · `:''}${state.meterNumerator||4}/${state.meterDenominator||4}`
        : 'Swipe or scroll to move every screen';
      const canControl=canControlScroll();
      $('scroll-up').disabled=!canControl; $('scroll-down').disabled=!canControl;
      screen.classList.toggle('can-scroll',canControl);
      if(active!==lastActive){renderRows(active);lastActive=active;}
    }
    if(prefs.clock)$('clock').textContent=new Date().toLocaleTimeString([],{hour:'2-digit',minute:'2-digit'});
    requestAnimationFrame(draw);
  };
  const setConnection=(ok,message)=>{$('connection').classList.toggle('connected',ok);$('connection span').textContent=message;};
  const acceptMessage=data=>{
    if(data.type==='hello')clientId=Number(data.clientId)||0;
    else if(data.type==='state'){
      state=data;
      const incomingKeyPitch=Number.isInteger(data.songKey)&&data.songKey>=0?data.songKey:
        (renderedLyrics===data.lyrics&&renderedSongId===(data.songId||'')?reportedKeyPitch:(parse(data.lyrics||'').find(row=>row.key)?.keyPitch??-1));
      if(renderedLyrics!==data.lyrics||renderedSongId!==(data.songId||'')||reportedKeyPitch!==incomingKeyPitch){
        renderedLyrics=data.lyrics;renderedSongId=data.songId||'';rows=parse(data.lyrics||'');
        reportedKeyPitch=incomingKeyPitch;
        syncKeyControls();refreshChords();
      }
    }
    else if(data.type==='pong'){
      const sent=Number(data.clientSent),received=performance.now(),measured=Number(data.hostMs)-(sent+received)/2;
      if(Number.isFinite(measured)){pingSamples.push(measured);if(pingSamples.length>9)pingSamples.shift();const sorted=[...pingSamples].sort((a,b)=>a-b);hostOffset=sorted[Math.floor(sorted.length/2)];}
    }
    else if(data.type==='nudge'){prefs.nudge+=Number(data.delta)||0;save();applyPreferences();}
    else if(data.type==='reset'){prefs.nudge=0;save();applyPreferences();}
  };
  const startPolling=()=>{
    if(polling)return; polling=true;
    const poll=async()=>{
      if(socket&&socket.readyState===WebSocket.OPEN){polling=false;return;}
      try{const response=await fetch(`/state?t=${Date.now()}`,{cache:'no-store'});if(response.ok){acceptMessage(await response.json());setConnection(true,socket&&socket.readyState===WebSocket.OPEN?'Connected':'HTTP only');}}catch(_){setConnection(false,'Reconnecting');}
      if(polling)setTimeout(poll,200);
    };
    poll();
  };
  const connect=()=>{
    if(socket&&(socket.readyState===WebSocket.CONNECTING||socket.readyState===WebSocket.OPEN))return;
    try{socket=new WebSocket(`${location.protocol==='https:'?'wss:':'ws:'}//${location.host}/ws`);}catch(_){startPolling();setTimeout(connect,1500);return;}
    socket.onopen=()=>{polling=false;retry=0;setConnection(true,'Connected');identify();if(pendingScrollLine!==null){socket.send(JSON.stringify({type:'scroll',line:pendingScrollLine}));pendingScrollLine=null;}ping();};
    socket.onmessage=event=>{let data;try{data=JSON.parse(event.data);}catch(_){return;}acceptMessage(data);};
    socket.onclose=async()=>{setConnection(false,'Reconnecting');startPolling();try{const response=await fetch('/capacity',{cache:'no-store'});if(await response.text()==='full'){showFull();return;}}catch(_){}setTimeout(connect,Math.min(6000,500*(2**Math.min(retry++,4))));};
    socket.onerror=()=>{setConnection(false,'Connection interrupted');startPolling();};
    const connectingSocket=socket;
    setTimeout(()=>{
      if(socket===connectingSocket&&connectingSocket.readyState===WebSocket.CONNECTING){try{connectingSocket.close();}catch(_){}setConnection(false,'Reconnecting');startPolling();}
    },5000);
    setTimeout(()=>{if(!socket||socket.readyState!==WebSocket.OPEN)startPolling();},1500);
  };
  const ping=()=>{if(socket&&socket.readyState===WebSocket.OPEN){socket.send(JSON.stringify({type:'ping',clientSent:performance.now()}));setTimeout(ping,1000);}};
  const controlScroll=delta=>{
    if(!canControlScroll())return;
    const indices=lyricBlocks().map(block=>block.index);if(!indices.length)return;
    const baseline=state.scrollLine>=0?state.scrollLine:(Number.isInteger(state.activeLine)&&state.activeLine>=0?state.activeLine:indices[0]);
    let pos=indices.findIndex(index=>index>=baseline);if(pos<0)pos=0;
    pos=Math.max(0,Math.min(indices.length-1,pos+delta));state.scrollLine=indices[pos];pendingScrollLine=state.scrollLine;lastActive=-2;
    if(socket&&socket.readyState===WebSocket.OPEN){socket.send(JSON.stringify({type:'scroll',line:state.scrollLine}));pendingScrollLine=null;}
  };
  const showFull=()=>{const full=document.createElement('div');full.id='full';full.textContent='LiveLyrics is already serving 8 devices. Ask the host to disconnect one, then refresh.';document.body.appendChild(full);};
  const requestWakeLock=async()=>{try{if('wakeLock'in navigator)wakeLock=await navigator.wakeLock.request('screen');}catch(_){}};
  $('gear').addEventListener('click',()=>settings.classList.toggle('hidden'));
  const fullscreenButton=$('fullscreen'),iosHelp=$('ios-fullscreen-help'),iosHelpClose=$('ios-help-close');
  if(fullscreenButton)fullscreenButton.addEventListener('click',async()=>{if(isIOS&&!isStandalone){if(iosHelp)iosHelp.classList.remove('hidden');return;}try{if(!document.fullscreenElement&&document.documentElement.requestFullscreen)await document.documentElement.requestFullscreen();else if(document.fullscreenElement&&document.exitFullscreen)await document.exitFullscreen();}catch(_){if(iosHelp)iosHelp.classList.remove('hidden');}});
  if(iosHelpClose)iosHelpClose.addEventListener('click',()=>iosHelp.classList.add('hidden'));
  document.addEventListener('fullscreenchange',()=>{$('fullscreen').textContent=document.fullscreenElement?'×':'⛶';$('fullscreen').setAttribute('aria-label',document.fullscreenElement?'Exit fullscreen':'Enter fullscreen');setTimeout(fitSheet,80);});
  const scheduleFit=()=>setTimeout(fitSheet,60);
  window.addEventListener('resize',scheduleFit); window.addEventListener('orientationchange',scheduleFit);
  if(window.visualViewport)window.visualViewport.addEventListener('resize',scheduleFit);
  if(window.ResizeObserver){const fitObserver=new ResizeObserver(scheduleFit);fitObserver.observe(document.querySelector('.now-card'));fitObserver.observe(lyrics);}
  if(document.fonts&&document.fonts.ready)document.fonts.ready.then(scheduleFit).catch(()=>{});
  $('scroll-up').addEventListener('click',()=>controlScroll(-2)); $('scroll-down').addEventListener('click',()=>controlScroll(2));
  const finishDrag=()=>{
    if(!dragging)return;dragging=false;pointerY=null;dragAccumulator=0;
    lyrics.classList.remove('finger-dragging');lyrics.style.transition='transform .2s cubic-bezier(.22,.72,.18,1)';lyrics.style.transform='translate3d(0,0,0)';
    setTimeout(()=>{if(!dragging){lyrics.style.removeProperty('transform');lyrics.style.removeProperty('transition');}},220);
  };
  const activePointers=new Map();
  const pointerDistance=()=>{const points=[...activePointers.values()];if(points.length<2)return 0;return Math.hypot(points[0].clientX-points[1].clientX,points[0].clientY-points[1].clientY);};
  lyrics.addEventListener('pointerdown',event=>{
    activePointers.set(event.pointerId,{clientX:event.clientX,clientY:event.clientY});
    if(activePointers.size>=2){pinchStartDistance=pointerDistance();pinchStartZoom=prefs.zoomRatio;finishDrag();return;}
    if(!canControlScroll())return;dragging=true;pointerY=event.clientY;dragAccumulator=0;
    lyrics.classList.add('finger-dragging');lyrics.style.transition='none';
    if(lyrics.setPointerCapture)lyrics.setPointerCapture(event.pointerId);
  });
  lyrics.addEventListener('pointermove',event=>{
    if(activePointers.has(event.pointerId))activePointers.set(event.pointerId,{clientX:event.clientX,clientY:event.clientY});
    if(activePointers.size>=2&&pinchStartDistance>0){
      event.preventDefault();const ratio=Math.max(.6,Math.min(1,pinchStartZoom*(pointerDistance()/pinchStartDistance)));
      prefs.zoomRatio=ratio;prefs.zoomPercent=Math.round(ratio*100);save();applyPreferences();fitSheet();return;
    }
    if(!dragging||pointerY===null||!canControlScroll())return;
    event.preventDefault();dragAccumulator+=pointerY-event.clientY;pointerY=event.clientY;
    const threshold=Math.max(18,Math.min(72,lyrics.clientHeight/Math.max(1,visibleRowCount()*1.65)));
    const steps=Math.min(3,Math.floor(Math.abs(dragAccumulator)/threshold));
    if(steps>0){const direction=dragAccumulator>0?1:-1;controlScroll(direction*steps);dragAccumulator-=direction*steps*threshold;}
    lyrics.style.transform=`translate3d(0,${-dragAccumulator}px,0)`;
  },{passive:false});
  const endPointer=event=>{activePointers.delete(event.pointerId);if(activePointers.size<2)pinchStartDistance=0;finishDrag();};
  lyrics.addEventListener('pointerup',endPointer);lyrics.addEventListener('pointercancel',endPointer);lyrics.addEventListener('pointerleave',event=>{if(activePointers.has(event.pointerId))endPointer(event);});
  screen.addEventListener('wheel',event=>{
    if(event.target.closest('#song-popover,[data-scroll]'))return;
    if(event.ctrlKey||event.metaKey){event.preventDefault();changeZoom(event.deltaY>0?-5:5);return;}
    if(Math.abs(event.deltaY)>0)controlScroll(event.deltaY>0?1:-1);
  },{passive:false});
  document.addEventListener('keydown',event=>{
    const tag=document.activeElement&&document.activeElement.tagName;
    if(event.key.toLowerCase()==='k'&&(event.ctrlKey||event.metaKey)){event.preventDefault();songOpen?closeSongs():openSongs();return;}
    if(songOpen){
      if(event.key==='Escape'){event.preventDefault();closeSongs();return;}
      if(event.key==='ArrowDown'||event.key==='ArrowUp'){event.preventDefault();moveSongHighlight(event.key==='ArrowDown'?1:-1);return;}
      if(event.key==='Home'||event.key==='End'){event.preventDefault();const entries=filteredSongs();songHighlight=event.key==='Home'?0:Math.max(0,entries.length-1);renderSongList();return;}
      if(event.key==='Enter'&&['INPUT','SELECT','TEXTAREA'].includes(tag)){const entries=filteredSongs();if(entries.length){event.preventDefault();selectSong(songHighlight);}return;}
    }
    if((event.ctrlKey||event.metaKey)&&!['INPUT','SELECT','TEXTAREA'].includes(tag)){
      if(event.key==='+'||event.key==='='||event.key==='-'||event.key==='_'){
        event.preventDefault();changeZoom(event.key==='-'||event.key==='_'?-5:5);return;
      }
      if(event.key==='0'){event.preventDefault();prefs.zoomRatio=1;prefs.zoomPercent=100;save();applyPreferences();refreshChords();return;}
    }
    if(event.key.toLowerCase()==='f'&&!['INPUT','SELECT','TEXTAREA'].includes(tag)){event.preventDefault();fullscreenButton?.click();return;}
    if(event.key!=='ArrowUp'&&event.key!=='ArrowDown')return;
    if(tag==='INPUT'||tag==='SELECT'||tag==='TEXTAREA')return;
    if(!canControlScroll())return;
    event.preventDefault();controlScroll(event.key==='ArrowUp'?-2:2);
  });
  $('role-confirm').addEventListener('click',()=>chooseRole($('role-first').value)); $('role').addEventListener('change',e=>chooseRole(e.target.value));
  $('target-key').addEventListener('change',event=>{
    const target=Number(event.target.value);if(originalKeyPitch<0||!Number.isInteger(target))return;
    prefs.targetKeys[songPreferenceKey()]=target;prefs.transpose=transposeBetween(originalKeyPitch,target);
    save();applyPreferences();refreshChords();
  });
  const changeZoom=delta=>{
    prefs.zoomRatio=Math.max(.6,Math.min(1,prefs.zoomRatio+delta/100));prefs.zoomPercent=Math.round(prefs.zoomRatio*100);
    save();applyPreferences();refreshChords();
  };
  $('zoom-out').addEventListener('click',()=>changeZoom(-5));
  $('zoom-in').addEventListener('click',()=>changeZoom(5));
  $('text-size').addEventListener('input',event=>{prefs.zoomPercent=Math.max(60,Math.min(100,Number(event.target.value)||100));prefs.zoomRatio=prefs.zoomPercent/100;save();applyPreferences();refreshChords();});
  $('source-key-choice').addEventListener('change',event=>{
    const value=event.target.value,preferenceKey=songPreferenceKey();
    if(value==='auto')delete prefs.sourceKeys[preferenceKey];
    else {const pitch=Number(value);if(!Number.isInteger(pitch)||pitch<0||pitch>11)return;prefs.sourceKeys[preferenceKey]=pitch;}
    save();syncKeyControls();refreshChords();
  });
  $('proportional').addEventListener('change',e=>{prefs.proportional=e.target.checked;save();applyPreferences();});
  $('show-chords').addEventListener('change',e=>{prefs.showChords=e.target.checked;save();applyPreferences();refreshChords();});
  $('show-clock').addEventListener('change',e=>{prefs.clock=e.target.checked;save();applyPreferences();});
  $('theme').addEventListener('change',e=>{prefs.theme=e.target.value;save();applyPreferences();});
  $('pill-position').addEventListener('change',e=>{prefs.pillPosition=e.target.value;save();applyPreferences();});
  songTrigger.addEventListener('click',()=>{songOpen?closeSongs({restoreFocus:false}):openSongs();});
  songTrigger.addEventListener('pointerenter',setSongIdle);songTrigger.addEventListener('pointerdown',setSongIdle);songTrigger.addEventListener('focus',setSongIdle);
  songBackdrop.addEventListener('click',()=>closeSongs({restoreFocus:false}));
  songSearch.addEventListener('input',()=>{songHighlight=0;renderSongList();});
  $('song-search-clear').addEventListener('click',()=>{songSearch.value='';songHighlight=0;renderSongList();songSearch.focus();});
  document.querySelectorAll('[data-nudge]').forEach(button=>button.addEventListener('click',()=>{prefs.nudge=button.dataset.nudge==='reset'?0:prefs.nudge+Number(button.dataset.nudge);save();applyPreferences();}));
  $('keep-awake').addEventListener('click',requestWakeLock); document.addEventListener('visibilitychange',()=>{if(document.visibilityState==='visible')requestWakeLock();});
  const reconnectNow=()=>{if(!socket||socket.readyState===WebSocket.CLOSED||socket.readyState===WebSocket.CLOSING){retry=0;connect();}};
  window.addEventListener('online',reconnectNow);window.addEventListener('pageshow',reconnectNow);document.addEventListener('visibilitychange',()=>{if(document.visibilityState==='visible')reconnectNow();});
  applyPreferences(); if(!prefs.role)$('role-setup').classList.remove('hidden'); connect(); requestWakeLock(); draw();
})();
