R"PAGE(<!doctype html>
<html lang="pt-BR"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1"><title>HydroThunderPORT</title>
<style>
:root{color-scheme:light;--page:#f4f6f8;--card:#fff;--ink:#191919;--soft:#5d6470;--line:#dfe3e8;--s1:#257de0;--s2:#f47230;--s3:#00b894;--band:#257de012;--bad:#c62f30;--good:#0a7a1c}
@media(prefers-color-scheme:dark){:root{color-scheme:dark;--page:#101318;--card:#191919;--ink:#efefef;--soft:#a3a8b0;--line:#30343b;--s1:#338ced;--s2:#e76624;--s3:#00a888;--band:#338ced1c;--bad:#ff8586;--good:#4fd065}}
*{box-sizing:border-box}body{margin:0;background:var(--page);color:var(--ink);font:16px/1.5 system-ui,"Segoe UI",sans-serif}
main{max-width:1120px;margin:auto;padding:32px 20px 80px}h1{font-size:28px;line-height:1.2;margin:0 0 4px}h2{font-size:20px;margin:40px 0 4px}h3{font-size:15px;margin:20px 0 2px}
p{margin:4px 0 12px;max-width:75ch}.soft{color:var(--soft)}.card{background:var(--card);border:1px solid var(--line);border-radius:10px;padding:16px;margin:12px 0}
.scroll{overflow-x:auto}table{border-collapse:collapse;width:100%;font-variant-numeric:tabular-nums}th,td{padding:7px 8px;text-align:right;border-bottom:1px solid var(--line);white-space:nowrap}td:first-child{white-space:normal}td{font-size:15px}
th{color:var(--soft);font-weight:500;font-size:13px;white-space:normal;vertical-align:bottom;line-height:1.25}th:first-child,td:first-child,.w{text-align:left}.w{white-space:normal;min-width:11em}
svg{display:block;width:100%;height:auto;overflow:visible}svg text{fill:var(--soft);font-size:12px}.key{display:flex;gap:18px;flex-wrap:wrap;color:var(--soft);font-size:13px;margin:2px 0 6px}.key i{display:inline-block;width:14px;height:3px;border-radius:2px;margin:0 6px 4px 0}
details{border-bottom:1px solid var(--line)}details:last-child{border:0}summary{cursor:pointer;padding:12px 0;display:grid;grid-template-columns:1fr auto;gap:12px}summary b{display:block}summary:focus-visible,button:focus-visible,input:focus-visible{outline:2px solid var(--s1);outline-offset:2px}
.lost{color:var(--bad);font-variant-numeric:tabular-nums;white-space:nowrap}.up{color:var(--good)}.down{color:var(--bad)}
#tip{position:fixed;pointer-events:none;background:var(--card);border:1px solid var(--line);border-radius:8px;padding:8px 10px;font-size:13px;box-shadow:0 4px 16px #0003;display:none;white-space:pre-line;font-variant-numeric:tabular-nums;z-index:9}
dl{display:grid;grid-template-columns:auto 1fr;gap:4px 16px;margin:0}dt{color:var(--soft)}dd{margin:0;overflow-wrap:anywhere}
@media(max-width:640px){summary{grid-template-columns:1fr}}
</style></head><body><main id="m"></main><div id="tip"></div>
<script>
"use strict";
const R=/*REPORT*/null;
const L=["pt","en","es"].includes(R.language)?R.language:"pt",T=(p,e,s)=>L=="pt"?p:L=="en"?e:s;
document.documentElement.lang={pt:"pt-BR",en:"en",es:"es"}[L];
const $=(tag,attr={},...kids)=>{const e=document.createElement(tag);for(const k in attr)k=="class"?e.className=attr[k]:e.setAttribute(k,attr[k]);e.append(...kids.filter(k=>k!=null));return e};
const num=(v,d=1)=>v==null?"–":v.toLocaleString(document.documentElement.lang,{minimumFractionDigits:d,maximumFractionDigits:d});
const clock=s=>{s=Math.max(0,s);return Math.floor(s/60)+":"+String(Math.floor(s%60)).padStart(2,"0")};
const m=document.getElementById("m"),tip=document.getElementById("tip");
const CAUSE={
 shaders:[T("Preparo de efeitos (shaders)","Effects being prepared (shaders)","Preparación de efectos (shaders)"),T("Desenhos esperaram o preparo de um efeito visto pela primeira vez. Na próxima corrida ele já está pronto.","Draws waited for an effect seen for the first time. It is ready for the next race.","Los dibujos esperaron un efecto visto por primera vez. En la próxima carrera ya está listo.")],
 disk:[T("Leitura do disco","Reading from the disk","Lectura del disco"),T("O jogo esperou dados do disco ou da memória de troca.","The game waited for data from the disk or from swap.","El juego esperó datos del disco o de la memoria de intercambio.")],
 gpu:[T("Placa de vídeo no limite","Graphics card at its limit","Tarjeta gráfica al límite"),T("O desenho do quadro levou todo o tempo disponível. Resolução, efeitos e suavização menores aliviam.","Drawing the frame took all the time there was. A lower resolution, effects or anti-aliasing help.","Dibujar el cuadro ocupó todo el tiempo. Menos resolución, efectos o suavizado ayudan.")],
 gpu_clock:[T("Placa de vídeo com frequência reduzida","Graphics card running slower","Tarjeta gráfica con frecuencia reducida"),T("A placa ocupou o quadro inteiro, mas trabalhando abaixo da velocidade que ela mesma atingiu: limite de energia, de temperatura ou economia.","The card took the whole frame while running below the speed it had reached: a power or temperature limit, or power saving.","La tarjeta ocupó todo el cuadro, pero por debajo de la velocidad que alcanzó: límite de energía, de temperatura o ahorro.")],
 renderer:[T("Processador: preparo dos desenhos","Processor: preparing the draws","Procesador: preparación de los dibujos"),T("A thread que prepara os desenhos ocupou um núcleo inteiro. O uso total do processador parece baixo porque os outros núcleos ficam livres.","The thread that prepares the draws filled one core. Total processor use looks low because the other cores are free.","El hilo que prepara los dibujos ocupó un núcleo entero. El uso total parece bajo porque los otros núcleos están libres.")],
 game:[T("Processador: lógica do jogo","Processor: the game itself","Procesador: lógica del juego"),T("A thread do jogo (física, barcos, regras) ocupou um núcleo inteiro.","The game's own thread (physics, boats, rules) filled one core.","El hilo del juego (física, barcos, reglas) ocupó un núcleo entero.")],
 cores:[T("Núcleos disputados","Cores in dispute","Núcleos disputados"),T("Uma thread importante ficou pronta sem núcleo livre: havia outros programas ou threads na frente.","An important thread was ready with no free core: other programs or threads were ahead of it.","Un hilo importante estaba listo sin núcleo libre: había otros programas o hilos delante.")],
 gpu_wait:[T("Espera pela tela ou pela placa","Waiting for the screen or the card","Espera de la pantalla o de la tarjeta"),T("O renderizador ficou parado esperando, sem que o desenho ocupasse o quadro: sincronização com a tela, limite de FPS externo ou fila de quadros.","The renderer stood waiting while drawing did not fill the frame: screen sync, an outside FPS limit or the frame queue.","El renderizador esperó sin que el dibujo llenara el cuadro: sincronización con la pantalla, un límite de FPS externo o la cola de cuadros.")],
 pacing:[T("Ritmo irregular","Uneven pace","Ritmo irregular"),T("A média ficou no alvo, mas alguns quadros chegaram tarde e os seguintes cedo. Nenhum dos lados estava lento.","The average held, but some frames came late and the next ones early. None of the sides was slow.","La media se mantuvo, pero algunos cuadros llegaron tarde y los siguientes temprano. Ninguno de los lados estaba lento.")],
 unknown:[T("Sem causa clara","No clear cause","Sin causa clara"),T("Nenhum dos lados medidos explica sozinho este trecho.","None of the measured sides explains this stretch by itself.","Ninguno de los lados medidos explica por sí solo este tramo.")]};
const where=t=>{let k=R.marks[0];for(const x of R.marks)if(x[0]<=t)k=x;return k};
const menus=T("Menus","Menus","Menús");
const table=(head,rows)=>$("div",{class:"card scroll"},$("table",{},$("thead",{},$("tr",{},...head.map(h=>$("th",{scope:"col"},h)))),$("tbody",{},...rows)));

// One chart: rows of [x, value...]; series [{name,at,color}].
function chart(rows,series,o){
 const W=1060,H=o.high||150,l=44,b=22,x0=rows[0][0],x1=rows[rows.length-1][0]||1,NS="http://www.w3.org/2000/svg";
 let top=o.top||0;for(const r of rows)for(const s of series)if(r[s.at]!=null)top=Math.max(top,r[s.at]);
 if(o.most)top=Math.min(top,o.most);const step=[1,2,5,10,20,25,50,100,200,250,500,1000,2000,5000].find(v=>top/v<=4)||top;top=Math.ceil(top/step)*step||1;
 const X=v=>l+(v-x0)/((x1-x0)||1)*(W-l),Y=v=>H-b-Math.min(v,top)/top*(H-b-8);
 const S=(t,a,text)=>{const e=document.createElementNS(NS,t);for(const k in a)e.setAttribute(k,a[k]);if(text!=null)e.textContent=text;return e};
 const svg=S("svg",{viewBox:`0 0 ${W} ${H}`,role:"img","aria-label":o.name});
 if(o.bands)R.marks.forEach((k,i)=>{if(!k[1])return;const a=X(k[0]),z=X(i+1<R.marks.length?R.marks[i+1][0]:x1);svg.append(S("rect",{x:a,y:8,width:Math.max(0,z-a),height:H-b-8,fill:"var(--band)"}));if(o.names&&z-a>70){const t=S("text",{x:a+5,y:21},k[2].replace(/ \(.*/,"").slice(0,Math.floor((z-a)/7)));svg.append(t)}});
 for(let v=0;v<=top;v+=step){svg.append(S("line",{x1:l,x2:W,y1:Y(v),y2:Y(v),stroke:"var(--line)"}),S("text",{x:l-6,y:Y(v)+4,"text-anchor":"end"},num(v,0)))}
 if(o.mark&&o.mark<top)svg.append(S("line",{x1:l,x2:W,y1:Y(o.mark),y2:Y(o.mark),stroke:"var(--soft)","stroke-dasharray":"5 4"}));
 for(let i=0;i<=6;i++){const v=x0+(x1-x0)*i/6;svg.append(S("text",{x:X(v),y:H-5,"text-anchor":i==6?"end":i?"middle":"start"},o.x?o.x(v):clock(v)))}
 for(const s of series){let d="",on=false;for(const r of rows){const v=r[s.at];if(v==null){on=false;continue}d+=(on?"L":"M")+X(r[0]).toFixed(1)+" "+Y(v).toFixed(1);on=true}
  svg.append(S("path",{d,fill:"none",stroke:s.color,"stroke-width":2,"stroke-linejoin":"round"}))}
 const line=S("line",{y1:8,y2:H-b,stroke:"var(--soft)",visibility:"hidden"});svg.append(line);
 svg.addEventListener("pointermove",e=>{const q=svg.getBoundingClientRect(),v=x0+((e.clientX-q.left)/q.width*W-l)/(W-l)*(x1-x0);let r=rows[0];for(const c of rows)if(Math.abs(c[0]-v)<Math.abs(r[0]-v))r=c;
  line.setAttribute("x1",X(r[0]));line.setAttribute("x2",X(r[0]));line.setAttribute("visibility","visible");
  tip.textContent=(o.x?o.x(r[0]):clock(r[0])+" · "+(where(r[0])[2]||menus))+"\n"+series.map(s=>s.name+": "+num(r[s.at])+" "+o.unit).join("\n");
  tip.style.display="block";tip.style.left=Math.min(e.clientX+14,innerWidth-tip.offsetWidth-8)+"px";tip.style.top=Math.max(8,e.clientY-tip.offsetHeight-12)+"px"});
 svg.addEventListener("pointerleave",()=>{tip.style.display="none";line.setAttribute("visibility","hidden")});
 const has=series.filter(s=>rows.some(r=>r[s.at]!=null));if(!has.length)return null;
 return $("div",{},o.name?$("h3",{},o.name):null,series.length>1?$("div",{class:"key"},...series.map(s=>$("span",{},$("i",{style:"background:"+s.color}),s.name))):null,svg);
}
const gameThread=T("Thread do jogo","Game thread","Hilo del juego"),drawThread=T("Preparo dos desenhos","Preparing draws","Preparación de dibujos"),card=T("Placa de vídeo","Graphics card","Tarjeta gráfica");

// ---- the page
const machine=Object.fromEntries(R.machine);
m.append($("h1",{},T("Análise de desempenho","Performance analysis","Análisis de rendimiento")),$("p",{class:"soft"},`HydroThunderPORT ${R.build} · ${R.started.replace(/(\d{4})(\d\d)(\d\d)-(\d\d)(\d\d).*/,"$1-$2-$3 $4:$5")} · ${machine.gpu||""}`));
{ // what to know first
 const all=R.tracks,bad=all.filter(t=>!t.holds),says=[];
 if(!all.length)says.push(T("Nenhuma corrida longa o bastante foi gravada. Uma pista conta a partir de 25 segundos depois de abrir.","No race long enough was recorded. A track counts from 25 seconds after it opens.","No se grabó ninguna carrera lo bastante larga. Una pista cuenta a partir de 25 segundos después de abrirse."));
 else if(!bad.length)says.push(T("Todas as pistas mantiveram o ritmo do jogo.","Every track kept the game's pace.","Todas las pistas mantuvieron el ritmo del juego."));
 else{const by={};for(const t of bad)(by[t.limit]=by[t.limit]||[]).push(t.name.replace(/ \(.*/,""));for(const c in by)says.push(CAUSE[c][0]+" ("+by[c].join(", ")+"). "+CAUSE[c][1])}
 m.append($("div",{class:"card"},...says.map(s=>$("p",{},s))));
}
if(R.tracks.length){
 m.append($("h2",{},T("Pistas","Tracks","Pistas")),$("p",{class:"soft"},T("Sem os primeiros 25 segundos de cada pista, que são carregamento e largada. “1% piores” é a média dos quadros mais lentos.","Without the first 25 seconds of each track: loading and the start. “1% low” is the average of the slowest frames.","Sin los primeros 25 segundos de cada pista: carga y salida. “1% peores” es la media de los cuadros más lentos.")));
 m.append(table([T("Pista","Track","Pista"),"FPS",T("1% piores","1% low","1% peores"),T("0,1% piores","0.1% low","0,1% peores"),T("Segundo mais lento","Slowest second","Segundo más lento"),T("Pior quadro","Worst frame","Peor cuadro"),T("Quadros atrasados","Late frames","Cuadros tarde"),T("Tempo abaixo do ritmo","Time below pace","Tiempo por debajo"),gameThread,drawThread,card,T("O que limitou","What limited it","Qué lo limitó")],
  R.tracks.map(t=>$("tr",{},...[t.name,num(t.fps),num(t.low1),num(t.low01),num(t.least),num(t.worst,0)+" ms",num(100*t.late/t.frames)+"%",num(100*t.below/t.seconds,0)+"%",num(t.mean.game)+" ms",num(t.mean.renderer??t.mean.work)+" ms",num(t.mean.gpu)+" ms"].map(v=>$("td",{},v)),$("td",{class:"w"},t.holds?T("Nada: manteve o ritmo","Nothing: it kept the pace","Nada: mantuvo el ritmo"):CAUSE[t.limit][0])))));
}
const S=R.seconds;
if(S.length>2){
 m.append($("h2",{},T("A sessão inteira","The whole session","La sesión entera")),$("p",{class:"soft"},T("Um ponto por segundo. As faixas coloridas são as corridas. Passe o cursor para ver os números.","One point a second. The tinted bands are the races. Hover for the numbers.","Un punto por segundo. Las franjas de color son las carreras. Pasa el cursor para ver los números.")));
 const box=$("div",{class:"card"}),one=(at,name,unit,o={})=>chart(S,[{name,at,color:"var(--s1)"}],{name:name+" ("+unit+")",unit,bands:true,...o});
 for(const c of [
  one(1,"FPS","FPS",{name:T("Quadros por segundo","Frames per second","Cuadros por segundo"),mark:60,top:60,names:true,high:190}),
  one(2,T("Quadro mais lento de cada segundo","Slowest frame of each second","Cuadro más lento de cada segundo"),"ms",{mark:16.67,most:100}),
  chart(S,[{name:gameThread,at:3,color:"var(--s1)"},{name:drawThread,at:4,color:"var(--s2)"},{name:card,at:5,color:"var(--s3)"}],{name:T("Tempo de cada lado por quadro (ms). A linha é 16,7 ms, o limite para 60 FPS","Time of each side per frame (ms). The line is 16.7 ms, the limit for 60 FPS","Tiempo de cada lado por cuadro (ms). La línea es 16,7 ms, el límite para 60 FPS"),unit:"ms",bands:true,mark:16.67,most:50,high:190}),
  one(7,T("Desenhos por quadro","Draws per frame","Dibujos por cuadro"),"",{name:T("Desenhos por quadro","Draws per frame","Dibujos por cuadro")}),
  one(9,T("Frequência da placa de vídeo","Graphics card clock","Frecuencia de la tarjeta gráfica"),"MHz"),
  one(8,T("Frequência do processador","Processor clock","Frecuencia del procesador"),"MHz"),
  one(11,T("Consumo informado pela placa ou APU","Power told by the card or APU","Consumo informado por la tarjeta o APU"),"W"),
  one(12,T("Consumo da bateria","Battery drain","Consumo de la batería"),"W"),
  one(14,T("Temperatura da placa de vídeo","Graphics card temperature","Temperatura de la tarjeta gráfica"),"°C"),
  one(13,T("Temperatura do processador","Processor temperature","Temperatura del procesador"),"°C"),
  one(16,T("Memória do jogo","The game's memory","Memoria del juego"),"MB"),
  one(18,T("Memória de vídeo do jogo","The game's graphics memory","Memoria de video del juego"),"MB")])if(c)box.append(c);
 m.append(box);
}
if(R.drops.length){
 m.append($("h2",{},T("Quedas","Drops","Caídas")),$("p",{class:"soft"},T(`${R.drops_total} no total; as piores primeiro, com as do carregamento no fim. A causa é a mais provável pelos números medidos.`,`${R.drops_total} in all; the worst first, those of the loading last. The cause is the most likely one from what was measured.`,`${R.drops_total} en total; las peores primero, las de la carga al final. La causa es la más probable según lo medido.`)));
 const box=$("div",{class:"card"});
 for(const d of R.drops){
  const k=where(d.from),x=$("details",{},$("summary",{},$("span",{},$("b",{},CAUSE[d.cause][0]),$("span",{class:"soft"},`${k[2]||menus}, ${clock(d.from-k[0])} ${T("depois de abrir","after opening","después de abrir")}${d.loading?T(" (carregamento ou largada)"," (loading or start)"," (carga o salida)"):""}`)),$("span",{class:"lost"},T(`${num(d.lost,0)} ms perdidos, pior quadro ${num(d.worst,0)} ms`,`${num(d.lost,0)} ms lost, worst frame ${num(d.worst,0)} ms`,`${num(d.lost,0)} ms perdidos, peor cuadro ${num(d.worst,0)} ms`))));
  x.addEventListener("toggle",()=>{if(!x.open||x.children.length>1)return;
   x.append($("p",{},CAUSE[d.cause][1]));
   if(d.line.length>2)x.append(chart(d.line,[{name:T("Quadro","Frame","Cuadro"),at:1,color:"var(--s1)"},{name:gameThread,at:2,color:"var(--s2)"},{name:card,at:4,color:"var(--s3)"}],{name:T("Quadro a quadro, de 2 s antes a 2 s depois (ms)","Frame by frame, 2 s before to 2 s after (ms)","Cuadro a cuadro, de 2 s antes a 2 s después (ms)"),unit:"ms",mark:16.67,high:170,x:v=>num(v,1)+" s"}));
   const row=(name,key,unit,dg=1)=>d.now[key]==null&&d.before[key]==null?null:$("tr",{},$("td",{},name),$("td",{},num(d.before[key],dg)+" "+unit),$("td",{},num(d.now[key],dg)+" "+unit));
   const t=table([T("Média","Average","Media"),T("5 s antes","5 s before","5 s antes"),T("Na queda","In the drop","En la caída")],[row(T("Quadro","Frame","Cuadro"),"ms","ms"),row(gameThread,"game","ms"),row(drawThread,"renderer","ms"),row(card,"gpu","ms"),row(T("Espera pela placa ou tela","Waiting for the card or screen","Espera de la tarjeta o pantalla"),"wait","ms"),row(T("Espera por efeitos","Waiting for effects","Espera de efectos"),"shader","ms"),row(T("Desenhos","Draws","Dibujos"),"draws","",0),row(T("Placa de vídeo","Graphics card","Tarjeta gráfica"),"gpu_mhz","MHz",0),row(T("Processador","Processor","Procesador"),"cpu_mhz","MHz",0),row(T("Consumo","Power","Consumo"),"power","W"),row(T("Espera por núcleo","Waiting for a core","Espera de núcleo"),"core_wait","%"),row(T("Faltas de página no disco","Page faults from disk","Fallos de página en disco"),"faults","/s",0)].filter(Boolean));
   t.className="scroll";x.append(t);
   const facts=[];if(d.kmh!=null)facts.push(T("Barco","Boat","Barco")+`: ${num(d.kmh,0)} km/h, x ${num(d.x,0)}, y ${num(d.y,0)}`);
   if(d.threads.length)facts.push(T("Threads mais ocupadas","Busiest threads","Hilos más ocupados")+": "+d.threads.map(t=>`${t[0]} ${num(t[1],0)}%`).join(", "));
   if(d.opened.length)facts.push(T("Arquivos abertos","Files opened","Archivos abiertos")+": "+d.opened.join(", "));
   for(const f of facts)x.append($("p",{class:"soft"},f))});
  box.append(x);
 }
 m.append(box);
}
if(R.tracks.some(t=>t.threads.length)){
 m.append($("h2",{},T("Threads","Threads","Hilos")),$("p",{class:"soft"},T("Quanto de um núcleo cada uma usou, em média. Perto de 100%, ela não consegue ir mais rápido.","How much of one core each used, on average. Near 100% it cannot go any faster.","Cuánto de un núcleo usó cada uno, en promedio. Cerca del 100% no puede ir más rápido.")));
 m.append(table([T("Pista","Track","Pista"),"1","2","3","4","5","6"],R.tracks.map(t=>$("tr",{},$("td",{},t.name),...[0,1,2,3,4,5].map(i=>$("td",{},t.threads[i]?`${t.threads[i][0]} ${num(t.threads[i][1],0)}%`:"–"))))));
}
{ // before and after
 const input=$("input",{type:"file",accept:".html,.json",id:"other"}),out=$("div");
 input.addEventListener("change",async()=>{out.replaceChildren();try{
  let text=await input.files[0].text();if(text.trimStart()[0]!="{"){const a=text.indexOf("const R=")+8;text=text.slice(a,text.indexOf(";\nconst L=",a))}
  const O=JSON.parse(text),rows=[];
  for(const t of R.tracks){const was=O.tracks.find(o=>o.name==t.name);if(!was)continue;
   const cell=(a,b,less,unit="")=>{if(a==null||b==null)return $("td",{},"–");const p=a?100*(b-a)/a:0;return $("td",{},`${num(a)} → ${num(b)}${unit} `,$("span",{class:Math.abs(p)<2?"soft":(p<0)==less?"up":"down"},(p>0?"+":"")+num(p,0)+"%"))};
   rows.push($("tr",{},$("td",{},t.name),cell(was.fps,t.fps,false),cell(was.low1,t.low1,false),cell(was.mean.game,t.mean.game,true," ms"),cell(was.mean.renderer??was.mean.work,t.mean.renderer??t.mean.work,true," ms"),cell(was.mean.gpu,t.mean.gpu,true," ms"),cell(was.mean.power,t.mean.power,true," W")))}
  out.append($("p",{class:"soft"},`${O.build}, ${O.started} → ${R.build}, ${R.started}`),rows.length?table([T("Pista","Track","Pista"),"FPS",T("1% piores","1% low","1% peores"),gameThread,drawThread,card,T("Consumo","Power","Consumo")],rows):$("p",{},T("As duas análises não têm pista em comum.","The two analyses have no track in common.","Los dos análisis no tienen pistas en común.")))
 }catch(e){out.append($("p",{},T("Este arquivo não é uma análise do HydroThunderPORT.","This file is not a HydroThunderPORT analysis.","Este archivo no es un análisis de HydroThunderPORT.")))}});
 m.append($("h2",{},T("Comparar com outra análise","Compare with another analysis","Comparar con otro análisis")),$("div",{class:"card"},$("p",{},$("label",{for:"other"},T("Escolha o relatorio.html ou o report.json mais antigo. Nada sai deste computador.","Pick the older relatorio.html or report.json. Nothing leaves this computer.","Elige el relatorio.html o report.json más antiguo. Nada sale de este equipo."))),input,out));
}
{ // machine
 const names={cpu:T("Processador","Processor","Procesador"),gpu:card,system:T("Sistema","System","Sistema"),memory:T("Memória","Memory","Memoria"),settings:T("Opções","Options","Opciones"),effects:T("Efeitos ligados","Effects on","Efectos activos")},dl=$("dl");
 for(const [k,v] of R.machine)dl.append($("dt",{},names[k]||k),$("dd",{},v=="0"?T("nenhum","none","ninguno"):v||"–"));
 dl.append($("dt",{},T("Custo da própria medição","Cost of measuring","Costo de la medición")),$("dd",{},`${num(R.frame_cost_us)} µs ${T("por quadro no jogo","per frame in the game","por cuadro en el juego")}; ${num(R.own_cpu)}% ${T("de um núcleo fora dele","of one core outside it","de un núcleo fuera de él")}${R.level=="deep"?T(". No modo detalhado, medir cada etapa também ocupa a placa de vídeo.",". In detailed mode, timing each stage takes graphics time too.",". En modo detallado, medir cada etapa también ocupa la tarjeta gráfica."):""}`));
 m.append($("h2",{},T("Este computador","This computer","Este equipo")),$("div",{class:"card"},dl));
 if(R.missing=="windows")m.append($("p",{class:"soft"},T("O Windows não informa frequências, temperaturas e consumo sem um programa extra, por isso eles não aparecem.","Windows does not tell clocks, temperatures and power without an extra program, so they are not here.","Windows no informa frecuencias, temperaturas ni consumo sin un programa extra, por eso no aparecen.")));
 else if(R.missing.includes("gpu"))m.append($("p",{class:"soft"},T("Esta placa de vídeo não informa uso, frequência e consumo ao sistema.","This graphics card does not tell the system its use, clock and power.","Esta tarjeta gráfica no informa al sistema su uso, frecuencia y consumo.")));
}
</script></body></html>
)PAGE"
