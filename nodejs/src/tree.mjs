import {groups} from './catalog.mjs'

// 单根树。parent 表示归类或包含，不代表某个计算必须先于另一个计算。
export function checkTree(tree){
  const errors=[],seen=new Set()
  if(!tree||typeof tree!=='object'||Array.isArray(tree)) return ['结构应为节点对象']
  if(tree.universe?.parent!==null) errors.push('根节点须为 universe 且 parent 为 null')
  for(const [id,node] of Object.entries(tree)){
    if(!/^[a-z][a-z0-9_]*$/.test(id)||!node||typeof node!=='object'||Array.isArray(node)){
      errors.push(id+' 节点格式错误');continue
    }
    if(typeof node.name!=='string'||!node.name.trim())errors.push(id+' 缺少名称')
    for(const k of Object.keys(node)) if(!['name','parent','model'].includes(k)) errors.push(id+' 未知属性 '+k)
    if(Object.hasOwn(node,'model')){
      if(typeof node.model!=='string'||!Object.hasOwn(groups,node.model)) errors.push(id+' 模型不存在')
      if(seen.has(node.model)) errors.push(id+' 模型重复挂载')
      seen.add(node.model)
    }
    const path=new Set()
    let p=id
    while(p!=='universe'){
      if(path.has(p)){errors.push(id+' 层级循环引用');break}
      path.add(p)
      p=tree[p]?.parent
      if(typeof p!=='string'||!Object.hasOwn(tree,p)){errors.push(id+' 父节点无效');break}
    }
  }
  for(const k of Object.keys(groups))if(!seen.has(k))errors.push(k+' 模型未挂载')
  return errors
}
