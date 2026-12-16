import test from 'node:test'
import assert from 'node:assert/strict'
import {readFileSync} from 'node:fs'
import {run,evaluate,checkShape} from '../src/engine.mjs'
import {checkTree} from '../src/tree.mjs'
import {inputs,outputs} from '../src/catalog.mjs'

const read=name=>JSON.parse(readFileSync(new URL(name,import.meta.url),'utf8'))
const ref=read('reference.json'), p=ref.parameters
const sample=(params={},changes={})=>run({version:1,parameters:{...p,...params},laws:{...ref.laws,...changes}},ref)
const b=sample().values
function near(n,target,eps=1e-8){
  assert.ok(Number.isFinite(n)&&Math.abs(n-target)<=Math.abs(target)*eps,n+' ≠ '+target)
}
test('世界树的模型挂载完整',()=>assert.deepEqual(checkTree(read('../structure.json')),[]))
test('拒绝孤儿、环和重复挂载',()=>{
  const t=read('../structure.json')
  t.molecules.parent='gone';t.web.parent='galaxy';t.satellite.model='atom'
  for(const pattern of [/父节点/,/循环/,/重复/]) assert.match(checkTree(t).join(),pattern)
})
test('工作配置的字段与目录一致',()=>assert.deepEqual(checkShape(read('../world.json')),[]))
test('参考模型的每个结果均有限，所有参数都有用途',()=>{
  const r=sample()
  assert.deepEqual(r.issues,[])
  assert.equal(Object.keys(r.values).length,Object.keys(outputs).length)
  assert.ok(Object.values(r.values).every(Number.isFinite))
  assert.deepEqual(Object.keys(inputs).filter(k=>!Object.values(r.deps).flat().includes(k)),[])
})
test('地球量级的引力和轨道周期',()=>{
  near(b.g,9.82,.001);near(b.period/86400,365.25,.0001);near(b.vesc,11186,.001);near(b.rho,5513,.001)
})
test('半径翻倍的标度律',()=>{
  const x=sample({R:2*p.R}).values
  near(x.g,b.g/4);near(x.rho,b.rho/8);near(x.vesc,b.vesc/Math.sqrt(2));near(x.period,b.period)
})
test('时钟、光锥和类空间隔',()=>{
  near(b.gamma,1.25);near(b.tau,8)
  near(sample({dt:1}).values.interval,0)
  assert.ok(sample({dt:0}).values.interval<0)
})
test('平直宇宙的物质稀释',()=>{
  near(b.H,p.H0);near(b.critical,8.53e-27,.001)
  const r=sample({scale:.5})
  near(r.values.matter,8*b.matter);near(r.values.redshift,1)
})
test('玻尔半径与氢结合能',()=>{
  near(b.bohr,5.29177e-11,.00001);near(b.bindingH/p.e,13.6057,.00001)
  near(b.alpha,1/137.036,.00001)
})
test('夸克与离子电荷',()=>{
  assert.equal(b.charge,0);near(sample({Ne:1}).values.charge,p.e);near(sample({Ne:3}).values.charge,-p.e)
})
test('氦核与中子衰变能量的量级',()=>{
  near(b.binding/p.e/1e6,28.296,.0001);near(b.Qbeta/p.e/1e6,.78233,.0001)
})
test('衰变遵循半衰期和初值条件',()=>{
  near(sample({t:b.half}).values.survival,.5)
  near(sample({t:0}).values.remaining,p.n0);near(sample({n0:0}).values.remaining,0)
})
test('按比例放大分子系数仍配平',()=>assert.ok(sample({xH:4,yO:2,zW:4}).ok))
test('等温零熵变及不等热容的热量守恒',()=>{
  const x=sample({T2:p.T1}).values
  near(x.entropy,0)
  const y=sample({C2:2000}).values
  assert.ok(y.entropy>0&&Math.abs(y.q1+y.q2)<1e-8);near(y.Tf,920/3)
})
test('相同量纲的等价改写可以计算并给出提醒',()=>{
  const r=sample({},{g:'M*G/(R*R)'})
  assert.ok(r.ok);near(r.values.g,b.g);assert.equal(r.issues[0].level,'warning')
})
test('表达式优先级与科学计数法',()=>{
  near(evaluate('-2^2+1e-2*3+sqrt(4)',()=>{}).n,-1.97)
})
test('拒绝错误结构和额外字段',()=>{
  assert.ok(!run(null).ok);assert.ok(!run({...ref,extra:true}).ok);assert.ok(!sample({R:'1'}).ok)
})
for(const [name,params,laws,pattern] of [
  ['零半径',{R:0},{},/大于零/],['真空光速上限',{v:p.c},{},/小于 c/],
  ['负绝对温度',{T1:-2},{},/大于零/],['密度未闭合',{Ol:.6},{},/平直模型/],
  ['非整数计数',{Z:2.2},{},/整数/],['氧不守恒',{yO:2},{},/氧原子数/],
  ['氢不守恒',{xH:1},{},/氢原子数/],['未束缚核',{mHe:1e-25},{},/应为正数/],
  ['遗漏平方',{},{g:'G*M/R'},/量纲/],['同量纲但错误系数',{},{g:'2*G*M/R^2'},/物理关系/],
  ['加法单位不一致',{},{g:'R+M'},/量纲/],['对有量纲量取对数',{},{entropy:'C1*ln(T1)'},/量纲/],
  ['不认识的变量',{},{g:'grav*M/R^2'},/未知变量/],
  ['循环引用',{},{g:'vesc',vesc:'g'},/循环引用/],
  ['除零',{},{g:'G*M/(R-R)^2'},/除数/],['半径超过轨道尺度',{R:1e200},{},/轨道半长轴/],['超大数',{a:1e200},{},/无穷/],
  ['脚本注入',{},{g:'globalThis.alert(1)'},/未知变量/],
  ['能量不平衡',{},{q2:'2*C2*(Tf-T2)'},/不守恒/],
  ['孤立系统熵减',{},{entropy:'-C1'},/总熵/],
  ['概率越界',{},{survival:'1.5'},/概率/]
]){
  test('拦截 '+name,()=>{
    const r=sample(params,laws)
    assert.equal(r.ok,false)
    assert.match(r.issues.filter(i=>i.level==='error').map(i=>i.message).join(),pattern)
  })
}
