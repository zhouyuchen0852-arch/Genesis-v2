import {inputs, outputs, units} from './catalog.mjs'

const one = units['1']
const own = (o,k) => Object.hasOwn(o,k)
const object = x => x !== null && typeof x === 'object' && !Array.isArray(x)
function fail(msg){ throw new Error(msg) }
function quantity(n, dim=one){
  if(!Number.isFinite(n)) fail('出现无穷或非数值，请检查数值范围和函数定义域')
  return {n,dim}
}
function dimension(d){
  return d.map((x,i)=> x ? ['kg','m','s','A','K'][i]+(x===1?'':'^'+x):'').filter(Boolean).join('·') || '1'
}
function requireDim(d, expected){
  if(d.some((x,i)=>x!==expected[i])) fail('量纲不符，得到 '+dimension(d)+'，需要 '+dimension(expected))
}
function combine(op, a, b){
  const x=a.n, y=b.n
  if(op==='+' || op==='-'){
    requireDim(b.dim,a.dim)
    return quantity(op==='+'? x+y:x-y,a.dim)
  }
  if(op==='/' && y===0) fail('除数不能为零')
  const n=op==='*'? x*y:x/y
  if(n===0 && x!==0 && y!==0) fail('数值下溢，请缩小输入量级差')
  return quantity(n,a.dim.map((v,i)=>v+(op==='*'?1:-1)*b.dim[i]))
}
function power(a,p){
  if(!Number.isFinite(p)||Math.abs(p)>32) fail('指数超出支持范围')
  if(a.n===0 && p<=0) fail('零的指数须为正数')
  const dim=a.dim.map(x=>x*p)
  if(!dim.every(Number.isSafeInteger)) fail('结果量纲指数必须为整数')
  const n=a.n**p
  if(n===0&&a.n!==0) fail('幂运算下溢')
  return quantity(n,dim)
}

export function tokenize(source){
  return source.match(/(?:\d+\.?\d*|\.\d+)(?:[eE][+-]?\d+)?|[a-zA-Z_]\w*|[^\s]/g) || []
}

// 仅解释算术表达式，不执行用户脚本。幂指数限定为带可选符号的数字。
export function evaluate(source,lookup){
  if(typeof source!=='string'||!source.trim()||source.length>256) fail('公式长度应为 1 至 256 个字符')
  const tokens=tokenize(source)
  let at=0
  const take=s=>tokens[at]===s && (++at>0)
  function atom(){
    if(take('(')){
      const a=expression()
      if(!take(')')) fail('缺少右括号')
      return a
    }
    const t=tokens[at++]
    if(!t) fail('表达式不完整')
    if(/^[\d.]/.test(t)) return quantity(Number(t))
    if(t==='pi') return quantity(Math.PI)
    if(take('(')){
      if(!['sqrt','ln','exp'].includes(t)) fail('不支持函数 '+t)
      const a=expression()
      if(!take(')')) fail('函数缺少右括号')
      if(t==='sqrt'){
        if(a.n<0) fail('不能对负数开平方')
        return power(a,0.5)
      }
      requireDim(a.dim,one)
      if(t==='ln' && a.n<=0) fail('对数的参数须为正数')
      return quantity(t==='ln'? Math.log(a.n):Math.exp(a.n))
    }
    return lookup(t)
  }
  function unary(){
    if(take('-')) return combine('*',quantity(-1),unary())
    if(take('+')) return unary()
    const a=atom()
    if(!take('^')) return a
    const sign=take('-')?-1:1
    return power(a,sign*Number(tokens[at++]))
  }
  function product(){
    let a=unary()
    while(['*','/'].includes(tokens[at])) a=combine(tokens[at++],a,unary())
    return a
  }
  function expression(){
    let a=product()
    while(['+','-'].includes(tokens[at])) a=combine(tokens[at++],a,product())
    return a
  }
  const result=expression()
  if(at!==tokens.length) fail('多余的符号 '+tokens[at]+'，乘法请写 *')
  return result
}

export const fractions=['Ob','Od','Ol']
export const integers=['Z','Nn','Ne','n0','particles','xH','yO','zW']
export const nonnegative=[...fractions,'Nn','Ne','n0','v','dt','dx','t']
const constants=['G','c','h','e','kB','ke','me','mp','mn','mHe','life','H0']
const fields={parameters:inputs,laws:outputs}
export function checkShape(config){
  if(!object(config)) return ['根节点须为 JSON 对象']
  const problems=[]
  if(config.version!==1) problems.push('version 必须为 1')
  function compare(obj,ref,path){
    for(const k of Object.keys(ref)) if(!own(obj,k)) problems.push('缺少 '+path+k)
    for(const k of Object.keys(obj)) if(!own(ref,k)) problems.push('未知字段 '+path+k)
  }
  compare(config,{version:1,...fields},'')
  for(const [section,ref] of Object.entries(fields)){
    const obj=config[section]
    if(!object(obj)){ problems.push(section+' 必须为对象'); continue }
    compare(obj,ref,section+'.')
    for(const key of Object.keys(ref)){
      if(!own(obj,key)) continue
      const ok=section==='parameters'?Number.isFinite(obj[key]):typeof obj[key]==='string'
      if(!ok) problems.push(section+'.'+key+' 需要'+(section==='parameters'?'有限数值':'字符串'))
    }
  }
  return problems
}

export function run(config,reference){
  const issues=[], values={}, deps={}, stack=[], failed=new Set()
  function issue(key,message,level='error'){ issues.push({key,level,message}) }
  const warn=(key,msg)=>issue(key,msg,'warning')
  function result(){
    return {ok:!issues.some(i=>i.level==='error'),issues,values,deps}
  }
  for(const msg of checkShape(config)) issue('config',msg)
  if(issues.length) return result()
  const {parameters:p,laws}=config
  for(const [k,n] of Object.entries(p)){
    if(nonnegative.includes(k)?n<0:n<=0) issue(k,nonnegative.includes(k)?'不能为负数':'必须大于零')
    if(fractions.includes(k)&&n>1) issue(k,'占比应在 0 与 1 之间')
    if(integers.includes(k)&&!Number.isInteger(n)) issue(k,'粒子数必须为整数')
    if(['Z','Ne','Nn','xH','yO','zW'].includes(k)&&n>1e12) issue(k,'计数超出本模型的整数运算范围')
    if(reference && constants.includes(k) && n!==reference.parameters[k]) warn(k,'已偏离参考常数，请复核相关实验参数')
  }
  if(p.v>=p.c) issue('v','有质量时钟的速率必须小于 c')
  if(Math.abs(p.Ob+p.Od+p.Ol-1)>1e-8) issue('Ol','平直模型要求 Ob + Od + Ol = 1，当前为 '+(p.Ob+p.Od+p.Ol))
  if(p.a<=p.R) issue('a','轨道半长轴须大于源星半径')
  if(p.scale<0.01) warn('scale','早期宇宙的辐射贡献可能不可忽略')
  if(p.R<=2*p.G*p.M/p.c**2) issue('R','半径已进入史瓦西半径，球形行星模型失效')
  else if(2*p.G*p.M/p.c**2/p.R>0.001) warn('R','表面引力较强，请检查牛顿近似')
  if(2*p.G*(p.M+p.Ms)/p.c**2/p.a>0.001) warn('a','轨道可能需要相对论修正')
  if(issues.some(i=>i.level==='error')) return result()

  function resolve(k){
    if(own(inputs,k)) return quantity(p[k],units[inputs[k][1]])
    if(!own(outputs,k)) fail('未知变量 '+k+'，请核对大小写')
    const dim=units[outputs[k][1]]
    if(own(values,k)) return quantity(values[k],dim)
    if(stack.includes(k)) fail('循环引用 '+[...stack,k].join(' → '))
    if(failed.has(k)) fail('上游公式 '+k+' 有误')
    stack.push(k)
    const refs=new Set()
    try{
      const q=evaluate(laws[k],name=>{ refs.add(name); return resolve(name) })
      requireDim(q.dim,dim)
      values[k]=q.n
      return q
    }catch(e){
      failed.add(k)
      issue(k,e.message)
      fail('上游公式 '+k+' 有误')
    }finally{
      stack.pop()
      deps[k]=[...refs]
    }
  }
  for(const k of Object.keys(outputs)){
    if(reference && laws[k]!==reference.laws[k]) warn(k,'公式与参考版本不同，量纲正确也无法保证定律正确')
    try{resolve(k)}catch{ /* 原始错误由 resolve 记录 */ }
  }
  const x=values
  function close(k,expected,scale=Math.max(Math.abs(expected),Math.abs(x[k]))){
    if(own(x,k) && Number.isFinite(expected) && Math.abs(x[k]-expected)>1e-9*scale)
      issue(k,'未满足参考物理关系，预期约 '+expected.toPrecision(6))
  }
  for(const k of ['g','vesc','rho','period','rs','force','rest','H','critical','Fc','alpha','bohr','bindingH','defect','binding','perNucleon','Qbeta','Tf','pressure','half']){
    if(x[k]<=0) issue(k,'在当前模型中应为正数')
  }
  close('g',p.G*p.M/p.R**2)
  close('vesc',Math.sqrt(2*x.g*p.R))
  close('period',2*Math.PI*Math.sqrt(p.a**3/(p.G*(p.Ms+p.M))))
  close('sum',1,10)
  close('Hin',2*p.xH)
  close('Hout',2*p.zW)
  close('Oin',2*p.yO)
  close('Oout',p.zW)
  if(p.xH!==p.zW) issue('xH','氢原子数不守恒，要求 x = z')
  if(2*p.yO!==p.zW) issue('yO','氧原子数不守恒，要求 2y = z')
  close('charge',(p.Z-p.Ne)*p.e)
  close('tau',p.dt*Math.sqrt(1-(p.v/p.c)**2))
  close('binding',x.defect*p.c**2)
  close('remaining',p.n0*x.survival)
  if(x.alpha>0.1) warn('alpha','电子的相对论效应可能显著，玻尔近似精度下降')
  if(x.gamma<1) issue('gamma','洛伦兹因子不能小于 1')
  if(x.survival<0||x.survival>1) issue('survival','概率超出 [0,1]')
  if(x.Tf<Math.min(p.T1,p.T2)-1e-10*p.T1||x.Tf>Math.max(p.T1,p.T2)+1e-10*p.T2) issue('Tf','平衡温度应介于两个初温之间')
  if(Math.abs(x.q1+x.q2)>1e-10*(p.C1*p.T1+p.C2*p.T2)) issue('q1','热量不守恒，检查 q1、q2 和 Tf')
  if(x.entropy< -1e-12*(p.C1+p.C2)) issue('entropy','孤立系统总熵不应减少')
  return result()
}
