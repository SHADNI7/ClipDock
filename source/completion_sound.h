#pragma once
#include <QByteArray>
#include <QtGlobal>
#include <cmath>
// Three original short, quiet, deterministic non-musical notification effects.
// PCM 24 kHz mono 16-bit. No external samples or audio capture.
inline QByteArray makeCompletionWave(int style,bool ok){
 if(style<1||style>3)return {};
 const int rate=24000,n=style==2?3120:style==3?5760:4800;QByteArray b;
 auto u16=[&](quint16 v){b.append(char(v&255));b.append(char(v>>8));};auto u32=[&](quint32 v){for(int i=0;i<4;i++)b.append(char((v>>(i*8))&255));};
 b.append("RIFF",4);u32(36+n*2);b.append("WAVEfmt ",8);u32(16);u16(1);u16(1);u32(rate);u32(rate*2);u16(2);u16(16);b.append("data",4);u32(n*2);
 quint32 rng=0x93d51f32u;double lp=0;const double pi2=6.283185307;
 for(int i=0;i<n;++i){double t=double(i)/rate,v=0;
  if(style==1){double env=qMin(1.,t/.012)*qMax(0.,1.-t/.2);double frequency=ok?680.+160.*qMin(1.,t/.10):390.-100.*qMin(1.,t/.10);v=1850.*env*std::sin(pi2*frequency*t);}
  else{rng=1664525u*rng+1013904223u;double noise=double((rng>>16)&65535)/32768.-1.;lp=.79*lp+.21*noise;
   auto pulse=[&](double dt){if(dt<0||dt>.10)return 0.;double env=qMin(1.,dt/.003)*std::exp(-dt/(style==2?.019:.025));double resonance=std::sin(pi2*(ok?820.:430.)*dt)*std::exp(-dt/.009);return env*(1100.*(noise-lp)+490.*resonance);};
   v=pulse(t);if(style==3)v+=.78*pulse(t-.115);
  }
  qint16 sample=qint16(qBound(-1850.,v,1850.));u16(quint16(sample));
 }return b;
}
