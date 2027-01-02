#pragma once
// Página do gerenciador de arquivos. Os nomes entram sempre por textContent.
static const char PAGINA[] = R"HTML(<!doctype html><html lang="pt-br"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1"><link rel="icon" href="data:,">
<title>Cartão SD</title><style>
:root{color-scheme:light dark;--f:#f4f6f7;--c:#fff;--t:#182028;--s:#5b6872;--b:#d8dee2;--v:#1f6f54;--p:#b3261e}
@media(prefers-color-scheme:dark){:root{--f:#10161d;--c:#18212a;--t:#f2f4f5;--s:#9aa7b0;--b:#2a353f;--v:#2b8f6d;--p:#e5675f}}
*{box-sizing:border-box}body{margin:0;background:var(--f);color:var(--t);font:16px/1.4 system-ui,sans-serif}
main{max-width:820px;margin:auto;padding:20px 16px}h1{font-size:22px;margin:0 0 12px}
button{font:inherit;min-height:40px;padding:6px 14px;border:1px solid var(--b);border-radius:6px;background:var(--c);color:var(--t);cursor:pointer}
button.v{background:var(--v);border-color:var(--v);color:#fff}button:disabled{opacity:.5;cursor:default}
#barra{display:flex;gap:8px;flex-wrap:wrap;margin-bottom:12px}#onde{margin:0 0 8px;overflow-wrap:anywhere}
#onde button{border:0;background:none;padding:4px;color:var(--t);text-decoration:underline}
ul{list-style:none;margin:0;padding:0;background:var(--c);border:1px solid var(--b);border-radius:8px}
li{display:flex;align-items:center;gap:10px;padding:6px 12px;border-top:1px solid var(--b)}li:first-child{border-top:0}
li .n{flex:1;min-width:0;overflow-wrap:anywhere;text-align:left;color:var(--t)}li button.n{border:0;background:none;padding:6px 0;font-weight:600}
.t{color:var(--s);font-size:14px;white-space:nowrap}li a.b,.z{padding:8px 4px;color:var(--t)}.z{border:0;background:none;text-decoration:underline}.x{color:var(--p);padding:6px 8px;border:0;background:none}
#msg{min-height:24px;margin:12px 0;color:var(--s)}#msg.e{color:var(--p)}progress{width:100%;accent-color:var(--v)}
body.solta ul{outline:3px dashed var(--v)}</style></head><body><main>
<h1>Cartão SD</h1><div id="barra"><button class="v" id="env">Enviar arquivos</button>
<button id="nova">Nova pasta</button><button id="tudo">Baixar esta pasta</button><button id="rec">Atualizar</button><button id="fmt" class="x">Formatar cartão</button><input type="file" id="arq" multiple hidden></div>
<p id="onde"></p><ul id="lista"></ul><p id="msg" role="status"></p><progress id="prog" max="1" value="0" hidden></progress></main><script>
const $=i=>document.getElementById(i),H={'X-SD':'1'};let dir='/',itens=[],ocupado=false;
const junta=n=>(dir=='/'?'':dir)+'/'+n,url=(r,p)=>'/api/'+r+'?p='+encodeURIComponent(p);
const diz=(t,e)=>{$('msg').textContent=t;$('msg').className=e?'e':''};
const tam=b=>{let u=['B','KB','MB','GB'],i=0;while(b>=1024&&i<3){b/=1024;i++}return b.toLocaleString('pt-BR',{maximumFractionDigits:i?1:0})+' '+u[i]};
const el=(t,c,x)=>{const e=document.createElement(t);if(c)e.className=c;if(x!=null)e.textContent=x;return e};
const trava=v=>{ocupado=v;document.querySelectorAll('button').forEach(b=>b.disabled=v)};
async function pede(u,o){let r;try{r=await fetch(u,o)}catch(e){throw Error('Sem resposta da placa. Confira se a tela "Arquivos" está aberta.')}
if(!r.ok)throw Error(await r.text()||'Erro '+r.status);return r}
async function abre(d){try{const l=await(await pede(url('lista',d))).json();dir=d;itens=l;desenha();return true}catch(e){diz(e.message,1);return false}}
function desenha(){const o=$('onde');o.textContent='';let c='';const r=el('button','','Cartão');r.onclick=()=>vai('/');o.append(r);
for(const p of dir.split('/').filter(Boolean)){c+='/'+p;const d=c,b=el('button','',p);b.onclick=()=>vai(d);o.append(' / ',b)}
itens.sort((a,b)=>b.d-a.d||a.n.localeCompare(b.n,'pt-BR',{numeric:true}));const u=$('lista');u.textContent='';
if(!itens.length)u.append(el('li','t','Pasta vazia'));
for(const i of itens){const l=el('li'),p=junta(i.n);if(i.d){const b=el('button','n',i.n+'/');b.onclick=()=>vai(p);const z=el('button','z','Baixar');z.onclick=()=>zipa(p);l.append(b,z)}
else{let n;if(i.v){n=el('a','n',i.n);n.href=url('baixar',p)+'&ver=1';n.target='_blank'}else n=el('span','n',i.n);
const a=el('a','b','Baixar');a.href=url('baixar',p);a.download=i.n;l.append(n,el('span','t',tam(i.t)),a)}
const x=el('button','x','Apagar');x.onclick=()=>apaga(i,p);l.append(x);u.append(l)}}
async function vai(d){diz('Abrindo...');if(await abre(d))diz('')}
async function zipa(p){diz('Medindo a pasta...');try{const m=await(await pede(url('medir',p))).json();
if(!m.n)return diz('Não há arquivos nesta pasta.');const a=el('a');a.href=url('zip',p);a.download=(p=='/'?'Cartão SD':p.split('/').pop())+'.zip';
document.body.append(a);a.click();a.remove();diz('Baixando '+m.n+(m.n==1?' arquivo':' arquivos')+' em um .zip ('+tam(m.t)+'). Espere terminar antes de usar esta página de novo.')}catch(e){diz(e.message,1)}}
async function apaga(i,p){if(!confirm('Apagar "'+i.n+'"? Não dá para desfazer.'))return;
try{await pede(url('apagar',p),{method:'POST',headers:H});await abre(dir);diz('Apagado: '+i.n)}catch(e){diz(e.message,1)}}
const manda=(f,p)=>new Promise((ok,nao)=>{const x=new XMLHttpRequest;x.open('POST',url('enviar',p));x.setRequestHeader('X-SD','1');
x.upload.onprogress=e=>{$('prog').value=e.total?e.loaded/e.total:0};
x.onload=()=>x.status==200?ok():nao(Error(x.responseText||'Erro '+x.status));x.onerror=()=>nao(Error('A conexão caiu durante o envio de '+f.name));x.send(f)});
async function envia(fs){if(ocupado||!fs.length)return;trava(true);$('prog').hidden=false;let k=0;
try{for(const f of fs){const j=itens.find(i=>i.n.toLowerCase()==f.name.toLowerCase());
if(j&&j.d)throw Error('Já existe uma pasta chamada '+f.name);if(j&&!confirm('Substituir "'+f.name+'"?'))continue;
diz('Enviando '+f.name+' ('+tam(f.size)+')');$('prog').value=0;await manda(f,junta(f.name));k++}
await abre(dir);diz(k==1?'1 arquivo enviado':k+' arquivos enviados')}catch(e){await abre(dir);diz(e.message,1)}
$('prog').hidden=true;trava(false)}
$('env').onclick=()=>$('arq').click();$('arq').onchange=async e=>{await envia([...e.target.files]);e.target.value=''};$('rec').onclick=()=>vai(dir);$('tudo').onclick=()=>zipa(dir);
$('fmt').onclick=async()=>{const q=prompt('Formatar apaga TODOS os arquivos do cartão, sem volta.\nDigite FORMATAR para continuar:');
if(q==null)return;if(q.trim().toUpperCase()!='FORMATAR')return diz('Nada foi apagado: a palavra não confere.');
trava(true);try{await pede('/api/formatar',{method:'POST',headers:H});for(let n=0;;){await new Promise(r=>setTimeout(r,1500));let s;
try{s=await(await pede('/api/formatar')).json();n=0}catch(e){if(++n>20)throw e;continue}
if(s.e=='pedido')diz('Confirme na tela da placa: toque em "Apagar tudo e formatar". O pedido vale por 1 minuto.');
else if(s.e=='formatando')diz('Formatando... Não desligue a placa.');
else{if(s.e=='pronto'){await abre('/');diz('Cartão formatado e testado. '+s.m)}else if(s.e=='falhou')diz(s.m,1);else diz('Formatação cancelada. Nada foi apagado.');break}}}catch(e){diz(e.message,1)}trava(false)};
$('nova').onclick=async()=>{const n=prompt('Nome da pasta:');if(!n||!n.trim())return;
try{await pede(url('pasta',junta(n.trim())),{method:'POST',headers:H});await abre(dir);diz('Pasta criada')}catch(e){diz(e.message,1)}};
addEventListener('dragover',e=>{e.preventDefault();document.body.className='solta'});
addEventListener('dragleave',e=>{if(!e.relatedTarget)document.body.className=''});
addEventListener('drop',e=>{e.preventDefault();document.body.className='';envia([...e.dataTransfer.files])});
vai('/');</script></body></html>)HTML";
