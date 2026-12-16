const $=id=>document.getElementById(id)
const icons={
  planet:'M4 14A8 8 0 1 1 10 20 M6 10Q-6 23 13 15T18 6',
  space:'M3 4L21 20M3 20L21 4M12 2V22M2 12H22',
  cosmos:'M21 14C19 24 1 23 4 10C6 2 18 4 16 12C15 17 8 15 10 11 M8 4Q16 0 21 7',
  atom:'M3 12a9 4 0 1 0 18 0a9 4 0 1 0 -18 0M12 3a4 9 0 1 0 0 18a4 9 0 1 0 0 -18',
  nuclear:'M6 4L18 4L23 12L18 20H6L1 12Z M8 12a4 4 0 1 0 8 0a4 4 0 1 0 -8 0',
  weak:'M2 12H7L10 3L14 21L17 12H22',
  chem:'M4 8L12 4L20 8V16L12 20L4 16ZM4 8L12 12L20 8M12 12V20',
  heat:'M9 14V5a3 3 0 0 1 6 0v9a5 5 0 1 1 -6 0M12 9V18',
  save:'M12 2V15M7 10L12 15L17 10 M4 15V21H20V15',
  import:'M12 16V3M7 8L12 3L17 8 M4 15V21H20V15',
  guide:'M2 12a10 10 0 1 0 20 0a10 10 0 1 0 -20 0M9 9a3 3 0 1 1 4 3l-1 2M12 17v.1',
  ok:'M2 12a10 10 0 1 0 20 0a10 10 0 1 0 -20 0M7 12l3.5 3.5L17 9'
}
const icon=k=>'<svg aria-hidden="true" width="16" height="16" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.65" stroke-linecap="round" stroke-linejoin="round"><path d="'+icons[k]+'"/></svg>'
for(const k of ['save','import','guide']) $(k).insertAdjacentHTML('afterbegin',icon(k))
const esc=s=>String(s).replaceAll('&','&amp;').replaceAll('<','&lt;').replaceAll('>','&gt;').replaceAll('"','&quot;')
const keys=Object.keys(groups)
const owner=k=>keys.find(g=>own(groups[g].inputs,k)||own(groups[g].outputs,k))
const sectionFor=k=>own(inputs,k)?'parameters':'laws'
const fmt=n=>!Number.isFinite(n)?'—':Math.abs(n)>=1e7||Math.abs(n)<.001&&n!==0?n.toExponential(5):String(+n.toPrecision(7))
const base=run(reference).values
const historyStack=[]
let atlasUI
let model=structuredClone(initial),active='planet',editing=false,report
function snapshot(){
  historyStack.push(structuredClone(model))
  if(historyStack.length>80)historyStack.shift()
}
function go(id,key){
  active=id
  if(key)editing=own(outputs,key)
  const group=groups[id]
  $('breadcrumb').innerHTML='本源宇宙<i>/</i><strong>'+group.section+'</strong>'
  $('id').textContent='MODEL  /  0'+(keys.indexOf(id)+1)
  $('title').textContent=group.title
  $('desc').textContent=group.note
  drawArt(id)
  $('fields').innerHTML=Object.entries(group.inputs).map(([k,[name,u]])=>
    '<div class="field"><label for="f-'+k+'">'+name+' <code>'+k+'</code><button class="back" data-back="'+k+'">恢复</button></label><div class="num"><input autocomplete="off" spellcheck="false" data-key="'+k+'" id="f-'+k+'"><span class="unit">'+(u==='1'?'无量纲':u)+'</span></div></div>').join('')
  $('count').textContent=Object.keys(group.inputs).length+' 项'
  $('edit').textContent=editing?'收起公式':'编辑公式'
  $('results').innerHTML=Object.entries(group.outputs).map(([k,[name,u]])=>
    '<div class="row"><div class="line"><b>'+name+'</b><div class="value"><span id="v-'+k+'"></span> <small>'+(u==='1'?'':u)+'</small></div></div><div class="line"><div class="formula" id="l-'+k+'"></div><span class="delta" id="d-'+k+'"></span></div>'+
    (editing?'<label for="f-'+k+'"><code>'+k+' =</code><button class="back" data-back="'+k+'">恢复</button></label><input autocomplete="off" spellcheck="false" id="f-'+k+'" data-key="'+k+'"><div class="refs" id="refs-'+k+'"></div>':'')+'</div>').join('')
  document.querySelectorAll('[data-key]').forEach(el=>{
    const k=el.dataset.key,s=sectionFor(k)
    el.value=model[s][k]
    let touched=false
    el.onfocus=()=>{touched=false}
    el.oninput=()=>{
      if(!touched){snapshot();touched=true}
      const str=el.value.trim()
      model[s][k]=s==='laws'?str:/^[+-]?(?:\d+\.?\d*|\.\d+)(?:[eE][+-]?\d+)?$/.test(str)&&Number.isFinite(+str)?+str:str
      refresh()
    }
  })
  refresh()
  if(key){
    const el=$('f-'+key)
    el.focus({preventScroll:true});el.scrollIntoView({block:'center'})
  }
}
function refresh(){
  report=run(model,reference)
  const problems=report.issues.map(x=>({...x}))
  for(const i of problems){
    if(i.key==='config') i.key=i.message.match(/^parameters\.(\w+)/)?.[1]||'config'
  }
  const errors=problems.filter(i=>i.level==='error'),warnings=problems.length-errors.length
  const changed=[...Object.keys(inputs),...Object.keys(outputs)].filter(k=>model[sectionFor(k)][k]!==reference[sectionFor(k)][k])
  $('nav').innerHTML=['天体结构','基础法则','物质结构'].map(sec=>'<h3>'+sec+'</h3>'+keys.filter(k=>groups[k].section===sec).map(k=>
    '<button data-tab="'+k+'" class="'+(k===active?'on':'')+'">'+icon(k)+groups[k].title+(errors.some(i=>owner(i.key)===k)?'<b>!</b>':'')+'</button>').join('')).join('')
  $('status').className=errors.length?'error':warnings?'warning':''
  $('status').innerHTML='<div class="summary">'+(errors.length?'':icon('ok'))+'<strong>'+(errors.length?errors.length+' 项错误':warnings?'计算完成':'检查通过')+(warnings?' · '+warnings+' 项提醒':'')+'</strong><span>'+
    (errors.length?'已暂停引用本次结果':Object.keys(report.values).length+' 条公式已计算')+' · '+changed.length+' 项改动</span></div>'+
    problems.sort((a,b)=>a.level.localeCompare(b.level)).map(i=>'<div class="issue '+i.level+'"><button data-jump="'+esc(i.key)+'">'+esc(i.key)+'</button>'+esc(i.message)+'</div>').join('')
  document.querySelectorAll('[data-key]').forEach(el=>{
    const k=el.dataset.key
    el.className=errors.some(i=>i.key===k)?'invalid':changed.includes(k)?'changed':''
    el.setAttribute('aria-invalid',String(el.className==='invalid'))
    el.title='基准值 '+reference[sectionFor(k)][k]
  })
  document.querySelectorAll('[data-back]').forEach(el=>el.hidden=!changed.includes(el.dataset.back))
  for(const k of Object.keys(groups[active].outputs)){
    const n=report.ok?report.values[k]:undefined,b=base[k]
    $('v-'+k).textContent=fmt(n)
    $('v-'+k).title='基准值 '+fmt(b)
    $('l-'+k).textContent=editing?'基准 '+fmt(b):k+' = '+model.laws[k]
    const ratio=(n-b)/Math.abs(b)*100
    $('d-'+k).textContent=n===undefined?'':n===b?'±0%':b===0||!Number.isFinite(ratio)?'Δ '+fmt(n-b):(ratio>0?'+':'')+fmt(+ratio.toPrecision(4))+'%'
    if(editing)$('refs-'+k).innerHTML='直接依赖 '+(report.deps[k]||[]).map(x=>'<button data-jump="'+x+'">'+x+'</button>').join(' ')
  }
  $('undo').disabled=historyStack.length===0
  $('save').disabled=!report.ok
  atlasUI?.sync(problems)
}
function replaceModel(next,id=active){
  snapshot();model=structuredClone(next);go(id)
}
document.addEventListener('click',e=>{
  const btn=e.target.closest('button')
  if(!btn)return
  const {tab,jump,back}=btn.dataset
  if(tab){if($('modal').open)$('modal').close();editing=false;go(tab);return}
  if(jump&&owner(jump)){go(owner(jump),jump);return}
  if(back){snapshot();const s=sectionFor(back);model[s][back]=reference[s][back];go(active);return}
})
$('undo').onclick=()=>{if(historyStack.length){model=historyStack.pop();go(active)}}
$('reset').onclick=()=>replaceModel(reference)
$('edit').onclick=()=>{editing=!editing;go(active)}
$('double').onclick=()=>{
  snapshot();model.parameters.R=2*reference.parameters.R;editing=false;go('planet')
}
$('fault').onclick=()=>{
  snapshot();model.laws.g='G*M/R';go('planet','g')
}
function popup(html){
  $('content').innerHTML=html
  $('modal').showModal()
}
$('guide').onclick=()=>atlasUI?.visible()?atlasUI.help():popup('<h2>从源星开始实验</h2><p>选择左侧或顶部的模型。输入 SI 数值，科学计数法可写成 <code>5.9722e24</code>。结果和相对基准的变化会立即更新。</p><p>在基准状态点击「半径翻倍」，表面重力应下降 75%。「模拟公式错误」会故意漏写半径的平方，点击恢复即可修复。</p><p>点「编辑公式」可修改方程和查看依赖。支持 <code>+ - * / ^ ( ) pi sqrt ln exp</code>，区分大小写。指数使用数值字面量，如 <code>R^2</code>。</p><p>红色错误会暂停结果展示和导出。黄色提醒表示偏离基准或近似可能失效。检查通过仅说明通过已实现的约束。</p><p>导出会保存全部参数和公式。导入将替换当前实验，可撤销。图像为示意，数据以推导结果为准。</p>')
$('save').onclick=()=>{
  if(!report.ok)return
  const link=document.createElement('a')
  link.href=URL.createObjectURL(new Blob([JSON.stringify(model,null,2)+'\n'],{type:'application/json'}))
  link.download='world.json';link.click();setTimeout(()=>URL.revokeObjectURL(link.href),1500)
}
$('import').onclick=()=>$('file').click()
$('file').onchange=async e=>{
  const file=e.target.files[0];if(!file)return
  e.target.value=''
  try{
    if(file.size>12000000)fail('文件须小于 12 MB')
    const cfg=JSON.parse(await file.text())
    if(cfg?.format==='genesis-atlas-1'){atlasUI.restore(cfg);return}
    const messages=checkShape(cfg)
    if(messages.length) fail(messages.slice(0,5).join('，'))
    replaceModel(cfg)
    atlasUI?.afterImport()
  }catch(err){popup('<h2>未能导入</h2><p>'+esc(err.message)+'</p><p>当前实验保持不变。</p>')}
}
go(active)
$('tree').onclick=()=>{
  function subtree(parent){
    const children=Object.entries(tree).filter(([,x])=>x.parent===parent)
    if(!children.length)return ''
    return '<ul>'+children.map(([id,x])=>'<li>'+esc(x.name)+(x.model?' <button data-tab="'+x.model+'">打开模型</button>':'')+subtree(id)+'</li>').join('')+'</ul>'
  }
  popup('<h2>世界结构总览</h2><p>树中列出世界的组成和分类。带按钮的节点已有可计算模型，其余节点仅描述结构。</p>'+subtree(null))
}
