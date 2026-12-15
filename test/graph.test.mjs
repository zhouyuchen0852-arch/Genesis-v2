import test from 'node:test'
import assert from 'node:assert/strict'
import {readFileSync} from 'node:fs'
import {createGraph,neighborhood,blankGraph,checkExtras} from '../src/graph.mjs'
import {run} from '../src/engine.mjs'
const read=name=>JSON.parse(readFileSync(new URL(name,import.meta.url),'utf8'))
const w=read('reference.json'),tree=read('../structure.json'),graph=createGraph(tree,w)
test('全图中结构与变量互不重名，每条边都有端点',()=>{
  assert.equal(graph.nodes.size,105)
  assert.equal(neighborhood(graph,'s:universe',Infinity).size,105)
  assert.ok(graph.nodes.has('s:life') && graph.nodes.has('v:life'))
  assert.equal(graph.edges.filter(e=>e.kind==='tree').length,27)
})
test('图谱依赖与基准物理引擎逐项相同',()=>{
  for(const [k,refs] of Object.entries(run(w).deps)){
    const actual=graph.nodes.get('v:'+k).ins.filter(e=>e.kind==='dep').map(e=>e.from.slice(2))
    assert.deepEqual(actual,refs)
  }
})
test('区分层级与计算方向，能追踪跨模型影响',()=>{
  assert.deepEqual([...neighborhood(graph,'v:R',Infinity,'out')].sort(),['v:R','v:g','v:rho','v:vesc'])
  assert.ok(neighborhood(graph,'v:G',Infinity,'out').has('v:matter'))
  assert.ok(neighborhood(graph,'v:tau',Infinity,'in').has('v:c'))
  assert.ok(!neighborhood(graph,'v:tau',1,'in').has('v:c'))
})
test('无效输入不清空图，科学计数法不引入元电荷，循环追踪能结束',()=>{
  const exp=structuredClone(w)
  exp.parameters.R=-1;exp.laws.g='vesc*1e-3+R+R';exp.laws.vesc='g'
  const g=createGraph(tree,exp)
  assert.deepEqual([...neighborhood(g,'v:g',Infinity,'in')].sort(),['v:R','v:g','v:vesc'])
  assert.ok(g.nodes.get('v:period').ins.length>1)
})
test('个人关联有反向链接，但不进入计算依赖',()=>{
  const data=blankGraph()
  data.notes['n:test']={title:'实验',text:'备忘'}
  data.links.push(['v:R','n:test'])
  assert.equal(checkExtras(data,tree,w),'')
  const g=createGraph(tree,w,data)
  assert.ok(neighborhood(g,'n:test').has('v:R'))
  assert.ok(!neighborhood(g,'v:R',Infinity,'out').has('n:test'))
  data.links.push(['n:test','v:R'])
  assert.match(checkExtras(data,tree,w),/重复/)
})
test('拒绝悬空连线、非法笔记与异常坐标',()=>{
  for(const patch of [{links:[['s:sky','v:fake']]},{notes:{'n:x':{title:'',text:''}}},{pins:{'v:g':[NaN,2]}}])
    assert.ok(checkExtras({...blankGraph(),...patch},tree,w))
})
