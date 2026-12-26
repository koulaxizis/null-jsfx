// node perf_web.js <id> <loop.f32>: CPU % of real time (median of 3) for 10 s signal + 3 s silence, block 512, defaults; and pdc
"use strict";
var fs=require("fs"), W=require("path").resolve(__dirname, "../../web")+"/";
var R=require(W+"runtime/eel-rt.js"), HOST=require(W+"runtime/null-fx.js");
var id=process.argv[2]; require(W+"fx/"+id+".js"); var FX=globalThis.NULLFX[id];
var b=fs.readFileSync(process.argv[3]); var src=new Float32Array(b.buffer,b.byteOffset,b.length/4);
var sr=48000,B=512,N=src.length/2,T=48000*3;
var nin=FX.inPins.length, nout=Math.max(2,FX.outPins.length);
var ph=[48,55,60,64,67,60,52,59];
var sig=[],tail=[],pdc=0;
for(var run=0;run<3;run++){
  R.random=Math.random;
  var fx=new HOST.Effect(FX,R,{srate:sr,blockSize:B,playing:true});
  var ins=[],outs=[];for(var c=0;c<nin;c++)ins.push(new Float64Array(B));for(c=0;c<nout;c++)outs.push(new Float64Array(B));
  var ts=0,tt=0,note=0;
  for(var n=0;n<N+T;n+=B){
    for(var i=0;i<B;i++){var k=n+i,l=k<N?src[2*k]:0,r=k<N?src[2*k+1]:0;if(nin>0)ins[0][i]=l;if(nin>1)ins[1][i]=r;for(c=2;c<nin;c++)ins[c][i]=0.5*(l+r);}
    var ev=[];
    if(n<N&&(n/B)%12===0){ev=[[0,0x80,ph[(note+7)%8],0],[1,0x90,ph[note%8],100]];note++;}
    fx.setTime({tempo:120,playing:true,position:n/sr,beat:n/sr*2,num:4,denom:4});
    var t0=process.hrtime.bigint();
    fx.process(ins,outs,B,nin,ev);
    var dt=Number(process.hrtime.bigint()-t0)/1e9;
    if(fx.midiOut)fx.midiOut.length=0;
    if(n<N)ts+=dt;else tt+=dt;
  }
  pdc=fx.pdc();sig.push(100*ts/(N/sr));tail.push(100*tt/(T/sr));
}
sig.sort(function(a,b){return a-b});tail.sort(function(a,b){return a-b});
console.log(sig[1].toFixed(4)+" "+tail[1].toFixed(4)+" "+pdc);
