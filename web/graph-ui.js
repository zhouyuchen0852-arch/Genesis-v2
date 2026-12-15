function initAtlas(){
  Object.assign(icons,{
    mapTab:'M6 10a3 3 0 1 0 0 6a3 3 0 1 0 0 -6 M17 2a3 3 0 1 0 0 6a3 3 0 1 0 0 -6 M18 16a3 3 0 1 0 0 6a3 3 0 1 0 0 -6 M8 11L15 7M9 14L15 18M18 8V16',
    labTab:'M8 3H16M10 3V10L4 20Q4 21 6 21H18Q20 21 20 20L14 10V3M8 14H16',
    fit:'M3 9V3H9 M15 3H21V9 M21 15V21H15 M9 21H3V15',
    prevNode:'M20 12H4L11 5M4 12L11 19',findIcon:'M3 10A7 7 0 1 0 17 10A7 7 0 1 0 3 10M15 15L21 21',
    relayout:'M4 11A8 8 0 1 1 6 18M4 5V11H10',
    centerNode:'M4 12a8 8 0 1 0 16 0a8 8 0 1 0 -16 0 M2 12H8M16 12H22M12 2V8M12 16V22',
    newNote:'M12 4V20M4 12H20',backup:icons.save
  })
  for(const k of ['mapTab','labTab','newNote','prevNode','fit','findIcon','centerNode','relayout','backup'])
    $(k).insertAdjacentHTML('afterbegin',icon(k))
  const colors={branch:'#f5c178',model:'#bd9aff',input:'#60dfc4',law:'#78b4ff',note:'#ff9dcb'}
  const dot=kind=>'<i class="point" style="--dot:'+colors[kind]+'"></i>'
  $('legend').innerHTML=Object.keys(colors).map(k=>'<span>'+dot(k)+graphKinds[k]+'</span>').join('')
  const lab=document.querySelector('.layout')
  const key='genesis-atlas-1:'+location.pathname
  const visible=()=>!$('atlas').hidden
  let extras=blankGraph(),graph,selected='s:universe',mode='all',issues=[],flags,past=[],stored=true
  try{
    const local=JSON.parse(localStorage.getItem(key))
    if(local&&!checkExtras(local,tree,model))extras=local
  }catch{stored=false}
  function persist(){
    try{localStorage.setItem(key,JSON.stringify(extras));stored=true}catch{stored=false}
    if($('saveState'))$('saveState').textContent=stored?'本机已保存':'请备份图谱'
  }
  const view=createMapView(colors,{
    pick:(id,local)=>choose(id,local?'local':mode,false),
    pin:(id,xy)=>{extras.pins[id]=xy;persist();if(selected===id)inspector()},
    tooltip:n=>n.name+(n.unit?' · '+n.key+' = '+display(n):'')+' · '+(n.ins.length+n.outs.length)+' 条连线'
  })
  function display(n){
    const value=n.kind==='input'?model.parameters[n.key]:report.ok?report.values[n.key]:undefined
    return fmt(value)+(n.unit==='1'?'':' '+n.unit)
  }
  function mark(){
    issues=report.issues.map(i=>({...i,key:i.key==='config'?i.message.match(/^parameters\.(\w+)/)?.[1]||'config':i.key}))
    const errors=new Set(issues.filter(i=>i.level==='error').map(i=>'v:'+i.key))
    const changed=new Set([...Object.keys(inputs),...Object.keys(outputs)].filter(k=>model[sectionFor(k)][k]!==reference[sectionFor(k)][k]).map(k=>'v:'+k))
    flags={errors,changed}
    $('diagnose').className=errors.size?'error':issues.length?'warning':''
    $('diagnose').innerHTML=(errors.size?'':icon('ok'))+(errors.size?errors.size+' 个节点错误':issues.length?issues.length+' 项提醒':'检查通过')+' · '+changed.size+' 项改动'
    $('graphUndo').disabled=!historyStack.length
  }
  function layout(reset=true){
    const n=graph.nodes.get(selected)
    if(mode==='tree'&&n.unit)mode='all'
    const depth=$('depth')
    if(!n.unit&&['in','out'].includes(depth.value))depth.value='1'
    depth.hidden=mode!=='local'
    for(const opt of depth.options)opt.disabled=!n.unit&&['in','out'].includes(opt.value)
    for(const btn of document.querySelectorAll('[data-scope]'))btn.classList.toggle('on',btn.dataset.scope===mode)
    let keep=new Set(graph.nodes.keys())
    if(mode==='tree')keep=new Set([...keep].filter(id=>!id.startsWith('v:')))
    if(mode==='local'){
      const directed=['in','out'].includes(depth.value)
      keep=neighborhood(graph,selected,directed?Infinity:+depth.value,directed?depth.value:'both')
    }
    view.arrange(graph,keep,mode,selected,flags,extras.pins,reset)
  }
  function sync(){
    if(!visible())return
    const old=graph
    graph=createGraph(tree,model,extras);mark()
    const relayout=!old||mode==='local'&&JSON.stringify(old.edges)!==JSON.stringify(graph.edges)
    layout(relayout);inspector()
  }
  function choose(id,scope=mode,locate=true,remember=true){
    if(!graph.nodes.has(id))return
    if(scope==='local'&&mode!=='local')$('depth').value='1'
    if(id!==selected&&remember){past.push(selected);if(past.length>80)past.shift()}
    const reset=scope!==mode||scope==='local'||mode==='tree'&&id.startsWith('v:')
    selected=id;mode=scope
    if(reset)layout()
    else{view.select(id);if(locate)view.center(id)}
    $('matches').hidden=true;$('searchNode').value=''
    inspector();$('inspector').scrollTop=0
  }
  function showMap(id){
    $('atlas').hidden=false;lab.hidden=true
    $('mapTab').classList.add('on');$('labTab').classList.remove('on')
    graph=createGraph(tree,model,extras);mark()
    if(id&&graph.nodes.has(id)){selected=id;mode='local';$('depth').value='1'}
    layout();inspector();window.scrollTo(0,0)
  }
  function showLab(group,field){
    $('atlas').hidden=true;lab.hidden=false
    $('labTab').classList.add('on');$('mapTab').classList.remove('on')
    window.scrollTo(0,0);editing=false;go(group||active,field)
  }
  $('labTab').onclick=()=>showLab(graph.nodes.get(selected)?.group)
  $('mapTab').onclick=()=>showMap()
  $('locate').onclick=()=>showMap('s:'+Object.keys(tree).find(id=>tree[id].model===active))
  $('scopes').onclick=e=>{
    const scope=e.target.closest('button')?.dataset.scope
    if(!scope)return
    if(scope==='tree'&&selected.startsWith('v:'))selected=graph.nodes.get(selected).ins.find(e=>e.kind==='member').from
    mode=scope;$('depth').value='1';layout();inspector()
  }
  $('depth').onchange=()=>layout()
  $('prevNode').onclick=()=>{let id;do{id=past.pop()}while(id&&!graph.nodes.has(id));if(id)choose(id,mode,true,false);else inspector()}
  $('centerNode').onclick=()=>view.center(selected)
  $('graphUndo').onclick=()=>$('undo').click()
  $('relayout').onclick=()=>{extras.pins={};persist();layout();inspector()}
  const hitButton=(n,cls='')=>'<button class="'+cls+'" data-pick="'+n.id+'">'+dot(n.kind)+esc(n.name)+(n.unit?'<code>'+n.key+'</code>':'')+'</button>'
  const search=$('searchNode')
  function find(){
    const query=search.value.trim()
    const hits=[...graph.nodes.values()].filter(n=>[n.name,n.key,n.text,n.group?groups[n.group].title:''].join(' ').toLowerCase().includes(query.toLowerCase()))
    const rank=n=>n.key===query?0:n.name===query?1:n.name.includes(query)?2:3
    hits.sort((a,b)=>rank(a)-rank(b))
    $('matches').innerHTML=hits.map(n=>hitButton(n)).join('')||'<small>无匹配节点</small>'
    $('matches').hidden=false
  }
  search.oninput=search.onfocus=find
  search.onkeydown=e=>{
    if(e.key==='Enter')$('matches').querySelector('button')?.click()
    if(e.key==='Escape')$('matches').hidden=true
    if(e.key==='ArrowDown'){$('matches').querySelector('button')?.focus();e.preventDefault()}
  }
  document.addEventListener('click',e=>{
    if(!e.target.closest('#finder'))$('matches').hidden=true
    const btn=e.target.closest('[data-pick]')
    if(btn){
      if($('modal').open)$('modal').close()
      choose(btn.dataset.pick)
    }
  })
  function delta(id){
    const n=graph.nodes.get(id)
    if(!report.ok||n.kind!=='law')return ''
    const a=base[n.key],b=report.values[n.key]
    if(a===b)return ''
    const d=100*((b-a)/Math.abs(a))
    const str=Number.isFinite(d)?(d>0?'+':'')+fmt(+d.toPrecision(4))+'%':'Δ '+fmt(b-a)
    return '<span class="delta" title="相对基准 '+fmt(a)+' → '+fmt(b)+'">'+str+'</span>'
  }
  function groupList(title,ids,manual=false){
    if(!ids.length)return ''
    return '<div class="block"><h3>'+title+' <small>'+ids.length+'</small></h3><div>'+ids.map(id=>{
      const button=hitButton(graph.nodes.get(id)).replace('</button>',delta(id)+'</button>')
      return manual?'<div class="parts">'+button+'<button title="移除关联" class="remove" data-unlink="'+id+'">×</button></div>':button
    }).join('')+'</div></div>'
  }
  function inspector(){
    const n=graph.nodes.get(selected),k=n.key,law=n.kind==='law'
    const prevTop=$('inspector').scrollTop
    $('prevNode').disabled=!past.length
    const get=(kind,out=false)=>(out?n.outs:n.ins).filter(e=>e.kind===kind).map(e=>out?e.to:e.from)
    const manual=[...get('manual'),...get('manual',true)]
    const title=n.group?groups[n.group].title:graphKinds[n.kind]
    let html='<div class="nodehead"><span class="badge" style="--dot:'+colors[n.kind]+'">'+dot(n.kind)+graphKinds[n.kind]+(n.group?'　/　'+title:'')+'</span>'+
      (extras.pins[n.id]?'<button id="unpin">取消固定</button>':'')+'</div><h1>'+esc(n.name)+(n.unit?'<code>'+k+'</code>':'')+'</h1>'
    if(n.unit){
      const baseline=law?base[k]:reference.parameters[k]
      html+='<div class="bigval">'+esc(display(n))+delta(n.id)+'</div><small>基准 '+fmt(baseline)+(n.unit==='1'?'':' '+n.unit)+'</small>'+
        '<div class="linehead"><span class="miniTitle">'+(law?'计算公式':'输入值 · SI')+'</span><button id="nodeReset">恢复基准</button></div>'+
        (law?'<textarea id="formulaBox" aria-label="计算公式" spellcheck="false" maxlength="256" rows="2">'+esc(model.laws[k])+'</textarea>':'<input id="graphInput" aria-label="输入值" value="'+esc(model.parameters[k])+'">')+
        '<div class="nodeActions"><button id="applyEdit" class="primary">应用修改</button><button id="nodeLab">进入实验室</button></div>'
    }else{
      const info=n.group?groups[n.group].note:n.id==='s:universe'?'从六条主干探索世界。选择模型可以查看参数、公式与计算关系。':n.kind==='note'?'个人笔记与手动关联仅用于整理思路。':'结构节点用于组织世界层级。可添加说明和关联，或展开局部图。'
      html+='<p>'+info+'</p>'
    }
    html+='<div id="nodeIssues">'+issues.filter(i=>i.key===k&&n.unit).map(i=>'<div class="'+i.level+'">'+esc(i.message)+'</div>').join('')+'</div>'+
      '<div class="nodeActions"><button id="nodeLocal">'+(mode==='local'?'返回全局':'局部关系')+'</button>'+
      (n.kind==='model'?'<button class="primary" id="nodeLab">进入实验室</button>':'')+
      (n.unit?'<button id="trace">'+(law&&!get('dep',true).length?'追溯来源':'追踪影响')+'</button>':'')+'<button id="addLink">＋ 关联</button></div>'
    const down=get('dep',true),reach=neighborhood(graph,selected,Infinity,'out')
    html+='<div id="nodeLinks">'+groupList('直接依赖',get('dep'))+groupList('直接影响',down)+
      groupList('间接影响',[...reach].filter(id=>id!==selected&&!down.includes(id)))+
      groupList('所属模型',get('member'))+groupList('下级结构',get('tree',true))+groupList('上级结构',get('tree'))+
      groupList('参数',get('member',true).filter(id=>graph.nodes.get(id).kind==='input'))+
      groupList('公式',get('member',true).filter(id=>graph.nodes.get(id).kind==='law'))+groupList('手动关联',manual,true)+'</div>'
    html+='<div class="block"><h3>节点笔记 <small id="saveState">'+(stored?'本机自动保存':'请备份图谱')+'</small></h3>'+
      '<textarea placeholder="记录假设、疑问或验证结果…" aria-label="节点笔记" rows="3" id="noteBody" maxlength="4000">'+esc(n.text)+'</textarea>'+
      (n.kind==='note'?'<div class="nodeActions"><button id="renameNote">重命名</button><button class="error" id="delNote">删除笔记</button></div>':'')+'</div>'
    $('nodeInfo').innerHTML=html;$('inspector').scrollTop=prevTop
    $('nodeLocal').onclick=()=>{mode=mode==='local'?'all':'local';$('depth').value='1';layout();inspector()}
    if(n.group)$('nodeLab').onclick=()=>showLab(n.group,n.unit?k:undefined)
    if($('unpin'))$('unpin').onclick=()=>{delete extras.pins[n.id];persist();layout();inspector()}
    if(n.unit){
      $('trace').onclick=()=>{mode='local';$('depth').value=law&&!get('dep',true).length?'in':'out';layout();inspector()}
      $('nodeReset').onclick=()=>{snapshot();model[sectionFor(k)][k]=reference[sectionFor(k)][k];go(active)}
      const field=$(law?'formulaBox':'graphInput')
      $('applyEdit').onclick=()=>{
        const value=field.value.trim()
        if(!law&&!(/^[+-]?(?:\d+\.?\d*|\.\d+)(?:[eE][+-]?\d+)?$/.test(value)&&Number.isFinite(+value))){
          $('nodeIssues').innerHTML='<div class="error">未应用，请输入有限的十进制数值。</div>';return
        }
        snapshot();model[sectionFor(k)][k]=law?value:+value;go(active)
      }
      field.onkeydown=e=>{if(e.key==='Enter'&&!e.isComposing){e.preventDefault();$('applyEdit').click()}}
    }
    $('noteBody').oninput=e=>{
      n.text=e.target.value
      extras.notes[n.id]={...extras.notes[n.id],text:n.text};persist()
    }
    $('addLink').onclick=()=>linkDialog(manual)
    $('nodeLinks').onclick=e=>{
      const id=e.target.dataset.unlink
      if(id){extras.links=extras.links.filter(pair=>!(pair.includes(id)&&pair.includes(selected)));persist();sync()}
    }
    if(n.kind==='note'){
      $('renameNote').onclick=()=>noteDialog(n)
      $('delNote').onclick=()=>confirmAction('删除笔记','笔记正文、固定位置与它的手动关联将一同删除。','确认删除',()=>{
        delete extras.notes[n.id];delete extras.pins[n.id];extras.links=extras.links.filter(pair=>!pair.includes(n.id))
        selected='s:universe';mode='all';persist();showMap()
      })
    }
  }
  function confirmAction(title,body,label,action){
    popup('<h2>'+title+'</h2>'+body+'<button id="confirmAction" class="primary">'+label+'</button>')
    $('confirmAction').onclick=()=>{if(action()!==false){$('modal').close();if($('noteBody')&&title==='新建笔记')$('noteBody').focus()}}
  }
  function noteDialog(n){
    if(!n&&(graph.nodes.size>=400||extras.links.length>=1500)){popup('已达到图谱容量上限');return}
    confirmAction(n?'重命名笔记':'新建笔记','<label for="noteTitle">标题</label><input maxlength="50" id="noteTitle" value="'+esc(n?.name||'')+'">'+
      (n?'':'<p>新笔记将关联到「'+esc(graph.nodes.get(selected).name)+'」。</p>'),'保存',()=>{
      const title=$('noteTitle').value.trim()
      if(!title){$('noteTitle').focus();return false}
      const id=n?.id||'n:'+crypto.getRandomValues(new Uint32Array(2)).join('-')
      extras.notes[id]={title,text:n?.text||''}
      if(!n)extras.links.push([selected,id])
      persist();sync();choose(id,'local')
    })
    $('noteTitle').focus()
    $('noteTitle').onkeydown=e=>{if(e.key==='Enter'&&!e.isComposing)$('confirmAction').click()}
  }
  $('newNote').onclick=()=>noteDialog()
  function linkDialog(manual){
    const candidates=[...graph.nodes.values()].filter(x=>x.id!==selected&&!manual.includes(x.id))
    if(!candidates.length||extras.links.length>=1500){popup('没有可添加的关联');return}
    confirmAction('添加手动关联','<p>从「'+esc(graph.nodes.get(selected).name)+'」连接到其他节点。粉色虚线不参与物理计算。</p><input id="linkTitle" placeholder="筛选节点" aria-label="筛选节点"><select id="linkTarget" size="7" aria-label="关联目标"></select>','建立关联',()=>{
      const id=$('linkTarget').value
      if(!id)return false
      extras.links.push([selected,id]);persist();sync();mode='local';$('depth').value='1';layout();inspector()
    })
    $('linkTitle').oninput=()=>{
      const q=$('linkTitle').value.trim()
      $('linkTarget').innerHTML=candidates.filter(n=>n.name.includes(q)||n.key.includes(q)).map(n=>'<option value="'+n.id+'">'+esc(n.name)+(n.unit?' · '+n.key:'')+'</option>').join('')
      $('linkTarget').selectedIndex=0
    }
    $('linkTitle').oninput();$('linkTitle').focus()
  }
  $('diagnose').onclick=()=>popup('<h2>全局检查</h2><p>点选错误或改动即可定位到节点。</p>'+
    (issues.length?issues.map(i=>'<button class="'+i.level+'" data-pick="v:'+i.key+'">'+esc(i.key+' · '+i.message)+'</button>').join(''):'<p>当前模型通过了已实现的检查。</p>')+
    [...flags.changed].map(id=>hitButton(graph.nodes.get(id),'linkHit')).join(''))
  $('backup').onclick=()=>{
    const a=document.createElement('a')
    a.href=URL.createObjectURL(new Blob([JSON.stringify({format:'genesis-atlas-1',world:model,graph:extras},null,2)],{type:'application/json'}))
    a.download='genesis-atlas.json';a.click();setTimeout(()=>URL.revokeObjectURL(a.href),1500)
  }
  function restore(file){
    const err=checkShape(file.world)[0]||checkExtras(file.graph,tree,file.world)
    if(err)fail(err)
    confirmAction('恢复图谱备份','<p>将替换本页的参数、公式、笔记、手动关联和固定位置。如需保留当前图谱，请先关闭此窗口并备份。</p>','恢复备份',()=>{
      extras=file.graph;model=file.world;selected='s:universe';mode='all';past=[];historyStack.length=0
      persist();go(active);showMap()
    })
  }
  function help(){
    popup('<h2>探索世界关系图</h2><p>点击节点阅读详情，双击查看局部图。滚轮或双指缩放，拖动空白平移。在全局或结构图拖动节点会固定位置，局部图只临时移动。</p><p>灰线连接层级，蓝线从被引用的量指向使用它的公式。选中节点看箭头。搜索区分精确符号的大小写，如 G 和 g。局部图可选一至三层或全部上游、下游。</p><p>输入新值或公式后点「应用修改」。金色外圈表示改动，红色表示错误。底部检查栏可定位问题。发生错误时仍显示公式中识别出的引用。</p><p>「新建笔记」会关联当前节点。粉色虚线表示手动关联，点击 × 解除。笔记、关联和固定位置尝试在当前浏览器保存。物理编辑可撤销，离开前请备份。</p><p>「备份图谱」包含物理配置和个人图谱，可通过「导入」恢复。「导出配置」只保存参数与公式，兼容 VS Code 工程。</p>')
  }
  showMap()
  return {visible,help,sync,restore,afterImport:()=>{if(visible())showMap()}}
}
atlasUI=initAtlas()
