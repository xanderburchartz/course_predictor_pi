// clang++ -std=c++17 -Isrc test/rate_of_turn_test.cpp src/rate_of_turn.cpp && ./a.out
// SPDX-License-Identifier: GPL-2.0-or-later
#include "rate_of_turn.h"
#include <cmath>
#include <cstdio>
#include <string>
static std::string S(std::string b){unsigned char c=0;for(char x:b)c^=x;char t[8];snprintf(t,8,"*%02X\r\n",c);return "$"+b+t;}
int bad=0; void C(const char*n,double a,double b){bool ok=(std::isnan(a)&&std::isnan(b))||std::fabs(a-b)<0.02;printf("%s %s %.3f (%.3f)\n",ok?"ok ":"BAD",n,a,b);bad+=!ok;}
double V(std::optional<double> v){return v?*v:NAN;}
int main(){
 C("0183 port",V(RateOfTurn::From0183("$HEROT,-3.188,A*04\r\n")),-3.188);
 C("0183 starboard",V(RateOfTurn::From0183(S("TIROT,30.0,A"))),30);
 C("0183 not valid",V(RateOfTurn::From0183(S("TIROT,30.0,V"))),NAN);
 C("0183 empty",V(RateOfTurn::From0183(S("TIROT,,A"))),NAN);
 C("0183 bad checksum",V(RateOfTurn::From0183("$HEROT,-3.188,A*05\r\n")),NAN);
 C("0183 other",V(RateOfTurn::From0183(S("HEHDT,205.1,T"))),NAN);
 // 30 deg/min = 0.0087266 rad/s = 279253 units
 auto n=[](int32_t r){uint32_t u=r;return std::vector<uint8_t>{1,uint8_t(u),uint8_t(u>>8),uint8_t(u>>16),uint8_t(u>>24),255,255,255};};
 C("n2k starboard",V(RateOfTurn::From127251(n(279253))),30);
 C("n2k port",V(RateOfTurn::From127251(n(-279253))),-30);
 C("n2k not available",V(RateOfTurn::From127251(n(0x7fffffff))),NAN);
 C("signalk",RateOfTurn::FromRadPerSec(0.0087266),30);
 C("ais -15",AisRateOfTurn(-15),-10.044); C("ais 126",AisRateOfTurn(126),708.7); C("ais 127",AisRateOfTurn(127),NAN); C("ais -127",AisRateOfTurn(-127),NAN); C("ais -128",AisRateOfTurn(-128),NAN); C("ais 0",AisRateOfTurn(0),0);
 RateOfTurn r; C("nothing",r.Get(0),NAN); r.Add(30,100); C("first",r.Get(100),30); C("old",r.Get(106),NAN); r.Add(30,100);
 // yaw of +-60 deg/min in 4 s around a turn of 20
 RateOfTurn y; double lo=1e9,hi=-1e9; for(double t=0;t<60;t+=0.1){y.Add(20+60*std::sin(t*2*M_PI/4),t); if(t>30){lo=std::fmin(lo,y.Get(t));hi=std::fmax(hi,y.Get(t));}} printf("yaw: %.1f..%.1f\n",lo,hi);
 C("0183 HDT",V(HeadingFrom0183(S("HEHDT,205.1,T"))),205.1); C("0183 HDG",V(HeadingFrom0183(S("HCHDG,98.0,,,2.0,E"))),98); C("0183 HDM",V(HeadingFrom0183(S("HCHDM,0.5,M"))),0.5);
 C("0183 HDG empty",V(HeadingFrom0183(S("HCHDG,,,,,"))),NAN); C("0183 no heading",V(HeadingFrom0183(S("TIROT,30.0,A"))),NAN);
 C("n2k heading",V(HeadingFrom127250({255,0x5c,0x3d,0xff,0x7f,0xff,0x7f,0xfd})),90.0); C("n2k heading not available",V(HeadingFrom127250({255,0xff,0xff,0xff,0x7f,0xff,0x7f,0xfd})),NAN);
 {TurnFromAngle f(15,5);double v=0;for(double t=0;t<60;t+=.1){f.Add(std::fmod(350+20*t/60,360),t);v=f.Get(t);}C("compass: ten a second",v,20);}
 // From an angle, once a second, as the plugin gets it.
 auto run=[](TurnFromAngle& f,double from,double to,auto angle){double v=NAN;for(double t=from;t<to;t+=1){f.Add(std::fmod(angle(t)+3600,360),t);v=f.Get(t);}return v;};
 auto range=[](TurnFromAngle& f,double from,double to,auto angle){double m=0;for(double t=from;t<to;t+=1){f.Add(std::fmod(angle(t)+3600,360),t);if(t>from+40)m=std::fmax(m,std::fabs(f.Get(t)));}return m;};
 {TurnFromAngle f(15,5);C("compass: turn over north",run(f,0,60,[](double t){return 350+20*t/60*1;}),20);}
 {TurnFromAngle f(15,5);C("compass: to port over north",run(f,0,60,[](double t){return 10-30*t/60;}),-30);}
 {TurnFromAngle f(15,5);run(f,0,5,[](double t){return 10*t;});C("compass: too few yet",f.Get(4),NAN);}
 {TurnFromAngle f(15,5);C("compass: slow drift is none",run(f,0,60,[](double t){return 100+2*t/60;}),0);}
 {TurnFromAngle f(15,5);run(f,0,40,[](double t){return 30*t/60;});C("compass: gone",f.Get(43),NAN);C("compass: gone, just now",std::isnan(f.Get(41)),0);}
 {TurnFromAngle f(15,5);run(f,0,40,[](double){return 80;});C("another compass 90 degrees off",run(f,40,60,[](double){return 170;}),0);}
 for(double p:{3.,4.,5.,6.,8.,10.}){TurnFromAngle f(15,5);char n[64];snprintf(n,64,"yaw of +-5 in %.0f s, straight on",p);C(n,range(f,0,300,[p](double t){return 200+5*std::sin(2*M_PI*t/p+.4);}),0);}
 for(double p:{4.,6.,8.}){TurnFromAngle f(15,5);double lo=1e9,hi=-1e9;for(double t=0;t<300;t+=1){f.Add(std::fmod(30*t/60+5*std::sin(2*M_PI*t/p),360),t);if(t>40){lo=std::fmin(lo,f.Get(t));hi=std::fmax(hi,f.Get(t));}}printf("turn of 30 with a yaw of +-5 in %.0f s: %.1f..%.1f\n",p,lo,hi);if(lo<22||hi>38)bad++;}
 {TurnFromAngle f(15,5);double at=0;for(double t=0;t<100;t+=1){f.Add(t<50?100:100+60*(t-50)/60,t);if(!at&&f.Get(t)>30)at=t-50;}printf("half of a turn that begins shows after %.0f s\n",at);}
 {TurnFromAngle f(20,6);unsigned r=7;auto noise=[&r]{r=r*1103515245+12345;return ((r>>16)%1000)/1000.*4-2;};C("GPS course +-2, straight on",range(f,0,600,[&](double){return 45+noise();}),0);}
 printf("%d bad\n",bad); return bad;}
