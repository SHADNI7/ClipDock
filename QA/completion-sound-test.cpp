#include "completion_sound.h"
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QSet>
#include <cstdio>
#include <cstdlib>
static int checks=0;
#define CK(x,msg) do{if(!(x)){std::fprintf(stderr,"FAIL %s\n",msg);return 1;}++checks;std::printf("PASS %s\n",msg);}while(0)
static quint16 u16(const QByteArray& b,int i){return quint16(quint8(b[i]))|quint16(quint8(b[i+1])<<8);}
static quint32 u32(const QByteArray& b,int i){return quint32(u16(b,i))|(quint32(u16(b,i+2))<<16);}
int main(int argc,char** argv){QCoreApplication a(argc,argv);CK(makeCompletionWave(0,true).isEmpty(),"off has no waveform");QSet<QByteArray> hashes;
 for(int style=1;style<=3;++style)for(bool ok:{false,true}){auto b=makeCompletionWave(style,ok);const int n=(b.size()-44)/2;
  CK(b.left(4)=="RIFF"&&b.mid(8,4)=="WAVE"&&u32(b,4)==quint32(b.size()-8)&&u32(b,40)==quint32(b.size()-44),"valid RIFF PCM length");
  CK(u16(b,20)==1&&u16(b,22)==1&&u32(b,24)==24000&&u16(b,34)==16,"24kHz mono16 PCM");
  CK(n==(style==2?3120:style==3?5760:4800),"short effect duration");
  int peak=0;double sum=0;for(int i=0;i<n;++i){int v=qint16(u16(b,44+i*2));peak=qMax(peak,qAbs(v));sum+=double(v)*v;}
  CK(peak>100&&peak<=1850&&std::sqrt(sum/n)<1000,"quiet bounded non-silent PCM");
  CK(qAbs(qint16(u16(b,44)))<8&&qAbs(qint16(u16(b,b.size()-2)))<100,"smooth attack and tail");
  CK(b==makeCompletionWave(style,ok),"deterministic exact same waveform");hashes.insert(QCryptographicHash::hash(b,QCryptographicHash::Sha256));std::printf("style=%d success=%d duration=%.3fs peak=%.2fdBFS RMS=%.2fdBFS\n",style,int(ok),n/24000.,20*std::log10(peak/32768.),20*std::log10(std::sqrt(sum/n)/32768.));
 }CK(hashes.size()==6,"six distinct success/failure effects");std::printf("PASS total=%d\n",checks);return 0;}
