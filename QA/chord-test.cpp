#include "chords.h"
#include <QKeyEvent>
#include <windows.h>
#include <set>
#include <iostream>
#include <stdexcept>
using C=ChordEngine::Chord;
static int checks=0;
void check(bool b,const char* s){++checks;if(!b)throw std::runtime_error(s);}
int main(){
    ChordEngine e; std::set<int> held, queried; int calls=0;
    auto sample=[&](bool suppress=false){queried.clear();calls=0;return e.sample([&](int k){++calls;queried.insert(k);return held.count(k)>0;},suppress);};
    QKeyEvent f(QEvent::KeyPress,Qt::Key_F1,Qt::NoModifier); check(ChordEngine::keyFromEvent(f)==VK_F1,"Qt F1");
    QKeyEvent one(QEvent::KeyPress,Qt::Key_1,Qt::KeypadModifier);check(ChordEngine::keyFromEvent(one)==VK_NUMPAD1,"Qt numpad");
    QKeyEvent native(QEvent::KeyPress,Qt::Key_unknown,Qt::ControlModifier,0,VK_RCONTROL,0);check(ChordEngine::keyFromEvent(native)==VK_CONTROL,"native normalized");
    check(ChordEngine::modifiersFromEvent(native)==C{VK_CONTROL},"mod capture");
    C a={VK_F1,'1'},b={VK_CONTROL,VK_F1,'2'};
    check(ChordEngine::text(a)=="F1 + 1","display");
    check(ChordEngine::fromJson(ChordEngine::toJson(b))==ChordEngine::canonical(b),"json roundtrip");
    check(ChordEngine::fromJson(QJsonArray{1.5}).empty(),"fraction rejected");
    check(ChordEngine::fromJson(QJsonArray{"1"}).empty(),"string rejected");
    check(ChordEngine::fromJson(QJsonArray{VK_SHIFT,VK_CONTROL}).empty(),"modifiers only rejected");
    check(!ChordEngine::valid(C{VK_F1,'1','2','3'}),"4 rejected");
    check(!ChordEngine::valid(C{VK_LBUTTON}),"mouse rejected");
    check(ChordEngine::canonical(C{VK_RSHIFT,'A',VK_LSHIFT})==C{VK_SHIFT,'A'},"dedup");
    check(e.assign(0,a),"assign 1");check(!e.assign(1,C{VK_F1}),"subset conflict");
    check(!e.assign(1,C{VK_F1,'1',VK_CONTROL}),"superset conflict");
    check(!e.assign(1,C{'1',VK_F1}),"duplicate conflict");
    check(e.assign(1,b),"overlap allowed");
    check(!e.assign(0,C{VK_CONTROL,VK_F1}),"replacement conflicts");
    check(e.binding(0)==ChordEngine::canonical(a),"existing binding retained");
    held={VK_F1,'1'};check(sample().empty(),"binding initially held ignored");
    held.clear();check(sample().empty(),"all release arms");
    check(queried==std::set<int>{VK_CONTROL,VK_F1,'1','2'}&&calls==4,"only assigned keys once");
    held={VK_F1};check(sample().empty(),"partial no fire");
    held.insert('1');check(sample()==std::vector<int>{0},"two normal keys fire");
    check(sample().empty(),"held no repeat");held.erase('1');check(sample().empty(),"partial release");
    held.insert('1');check(sample().empty(),"partial re-press no repeat");
    held.clear();sample();held={'1'};sample();held.insert(VK_F1);check(sample()==std::vector<int>{0},"reverse press order");
    held.clear();sample();held={VK_CONTROL,VK_F1,'2'};check(sample()==std::vector<int>{1},"3-key fire");
    held.clear();sample();held={VK_F1,'1'};check(sample(true).empty(),"suppressed");check(queried.empty()&&calls==0,"no polling during suppression");
    check(sample().empty(),"dismiss while held ignored");
    held.clear();check(sample(true).empty(),"suppressed release");
    held={VK_F1,'1'};check(sample().empty(),"dismiss and press before observed release ignored");
    held.clear();sample();held={VK_F1,'1'};check(sample()==std::vector<int>{0},"rearmed after release");
    held.clear();sample();held={VK_CONTROL,VK_F1,'1','2'};check(sample().empty(),"ambiguous simultaneous shared chords suppressed");check(sample().empty(),"ambiguous held does not fire");held.clear();sample();held={VK_F1,'1'};check(sample()==std::vector<int>{0},"release rearms independent prefix");
    check(e.assign(0,{}),"clear");check(e.binding(0).empty(),"cleared");
    held.clear();sample();check(queried==std::set<int>{VK_CONTROL,VK_F1,'2'},"cleared keys not polled");
    std::cout<<"PASS "<<checks<<" chord checks\n";
}