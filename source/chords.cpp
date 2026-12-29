#include "chords.h"
#include <QKeyEvent>
#include <QStringList>
#include <algorithm>
#include <cmath>
#include <windows.h>

namespace {
int normalize(int key) {
    switch (key) {
        case VK_LCONTROL: case VK_RCONTROL: return VK_CONTROL;
        case VK_LSHIFT: case VK_RSHIFT: return VK_SHIFT;
        case VK_LMENU: case VK_RMENU: return VK_MENU;
        case VK_RWIN: return VK_LWIN;
        default: return key;
    }
}
int priority(int k) {
    switch(k) {
        case VK_CONTROL: return 0; case VK_MENU: return 1;
        case VK_SHIFT: return 2; case VK_LWIN: return 3;
        default: return 4;
    }
}
bool allowed(int k) {
    if (priority(k)<4 || (k>='0'&&k<='9') || (k>='A'&&k<='Z') ||
        (k>=VK_F1&&k<=VK_F24) || (k>=VK_NUMPAD0&&k<=VK_DIVIDE)) return true;
    switch(k) {
        case VK_SPACE: case VK_TAB: case VK_ESCAPE: case VK_RETURN: case VK_BACK:
        case VK_PRIOR: case VK_NEXT: case VK_END: case VK_HOME:
        case VK_LEFT: case VK_UP: case VK_RIGHT: case VK_DOWN:
        case VK_INSERT: case VK_DELETE: case VK_PAUSE: case VK_SNAPSHOT:
        case VK_CAPITAL: case VK_NUMLOCK: case VK_SCROLL:
        case VK_OEM_1: case VK_OEM_PLUS: case VK_OEM_COMMA: case VK_OEM_MINUS:
        case VK_OEM_PERIOD: case VK_OEM_2: case VK_OEM_3: case VK_OEM_4:
        case VK_OEM_5: case VK_OEM_6: case VK_OEM_7: case VK_OEM_102: return true;
        default: return false;
    }
}
QString label(int k) {
    if ((k>='0'&&k<='9') || (k>='A'&&k<='Z')) return QString(QChar(static_cast<char16_t>(k)));
    if (k>=VK_F1&&k<=VK_F24) return QStringLiteral("F%1").arg(k-VK_F1+1);
    if(k>=VK_NUMPAD0&&k<=VK_NUMPAD9) return QStringLiteral("Num %1").arg(k-VK_NUMPAD0);
    switch(k) {
        case VK_CONTROL: return "Ctrl"; case VK_SHIFT: return "Shift"; case VK_MENU: return "Alt"; case VK_LWIN: return "Win";
        case VK_SPACE: return "Space"; case VK_TAB: return "Tab"; case VK_ESCAPE: return "Esc"; case VK_RETURN: return "Enter"; case VK_BACK: return "Backspace";
        case VK_PRIOR: return "PgUp"; case VK_NEXT: return "PgDn"; case VK_END: return "End"; case VK_HOME: return "Home";
        case VK_LEFT: return "Left"; case VK_UP: return "Up"; case VK_RIGHT: return "Right"; case VK_DOWN: return "Down";
        case VK_INSERT: return "Ins"; case VK_DELETE: return "Del"; case VK_PAUSE: return "Pause"; case VK_SNAPSHOT: return "PrintScreen";
        case VK_CAPITAL: return "CapsLock"; case VK_NUMLOCK: return "NumLock"; case VK_SCROLL: return "ScrollLock";
        case VK_MULTIPLY: return "Num *"; case VK_ADD: return "Num +"; case VK_SEPARATOR: return "Num Sep"; case VK_SUBTRACT: return "Num -";
        case VK_DECIMAL: return "Num ."; case VK_DIVIDE: return "Num /";
        case VK_OEM_1: return ";"; case VK_OEM_PLUS: return "="; case VK_OEM_COMMA: return ","; case VK_OEM_MINUS: return "-";
        case VK_OEM_PERIOD: return "."; case VK_OEM_2: return "/"; case VK_OEM_3: return "`"; case VK_OEM_4: return "[";
        case VK_OEM_5: return "\\"; case VK_OEM_6: return "]"; case VK_OEM_7: return "'"; case VK_OEM_102: return "OEM102";
        default: return {};
    }
}
bool subset(const ChordEngine::Chord& a,const ChordEngine::Chord& b) {
    return std::all_of(a.begin(),a.end(),[&](int k){return std::find(b.begin(),b.end(),k)!=b.end();});
}
}
int ChordEngine::keyFromEvent(const QKeyEvent& event) {
    if (event.nativeVirtualKey()) {
        int native = normalize(static_cast<int>(event.nativeVirtualKey()));
        return allowed(native)?native:0;
    }
    const int key = event.key();
    const bool numpad=event.modifiers().testFlag(Qt::KeypadModifier);
    if(key>=Qt::Key_0&&key<=Qt::Key_9) return numpad?VK_NUMPAD0+key-Qt::Key_0:'0'+key-Qt::Key_0;
    if(key>=Qt::Key_A&&key<=Qt::Key_Z) return 'A'+key-Qt::Key_A;
    if(key>=Qt::Key_F1&&key<=Qt::Key_F24) return VK_F1+key-Qt::Key_F1;
    switch(key) {
        case Qt::Key_Control:return VK_CONTROL; case Qt::Key_Shift:return VK_SHIFT;
        case Qt::Key_Alt:return VK_MENU; case Qt::Key_Meta:return VK_LWIN;
        case Qt::Key_Space:return VK_SPACE; case Qt::Key_Tab: case Qt::Key_Backtab:return VK_TAB;
        case Qt::Key_Escape:return VK_ESCAPE; case Qt::Key_Enter: case Qt::Key_Return:return VK_RETURN;
        case Qt::Key_Backspace:return VK_BACK; case Qt::Key_PageUp:return VK_PRIOR; case Qt::Key_PageDown:return VK_NEXT;
        case Qt::Key_End:return VK_END; case Qt::Key_Home:return VK_HOME;
        case Qt::Key_Left:return VK_LEFT; case Qt::Key_Up:return VK_UP; case Qt::Key_Right:return VK_RIGHT; case Qt::Key_Down:return VK_DOWN;
        case Qt::Key_Insert:return VK_INSERT; case Qt::Key_Delete:return VK_DELETE; case Qt::Key_Pause:return VK_PAUSE; case Qt::Key_Print:return VK_SNAPSHOT;
        case Qt::Key_CapsLock:return VK_CAPITAL; case Qt::Key_NumLock:return VK_NUMLOCK; case Qt::Key_ScrollLock:return VK_SCROLL;
        case Qt::Key_Semicolon:return VK_OEM_1; case Qt::Key_Equal:return VK_OEM_PLUS;
        case Qt::Key_Plus:return numpad?VK_ADD:VK_OEM_PLUS; case Qt::Key_Asterisk:return numpad?VK_MULTIPLY:0;
        case Qt::Key_Comma:return VK_OEM_COMMA; case Qt::Key_Minus:return numpad?VK_SUBTRACT:VK_OEM_MINUS;
        case Qt::Key_Period:return numpad?VK_DECIMAL:VK_OEM_PERIOD; case Qt::Key_Slash:return numpad?VK_DIVIDE:VK_OEM_2;
        case Qt::Key_QuoteLeft:return VK_OEM_3; case Qt::Key_BracketLeft:return VK_OEM_4; case Qt::Key_Backslash:return VK_OEM_5;
        case Qt::Key_BracketRight:return VK_OEM_6; case Qt::Key_Apostrophe:return VK_OEM_7;
        default:return 0;
    }
}
ChordEngine::Chord ChordEngine::modifiersFromEvent(const QKeyEvent& event) {
    Chord out;
    auto mods=event.modifiers();
    if(mods.testFlag(Qt::ControlModifier)) out.push_back(VK_CONTROL);
    if(mods.testFlag(Qt::AltModifier)) out.push_back(VK_MENU);
    if(mods.testFlag(Qt::ShiftModifier)) out.push_back(VK_SHIFT);
    if(mods.testFlag(Qt::MetaModifier)) out.push_back(VK_LWIN);
    return out;
}
ChordEngine::Chord ChordEngine::canonical(Chord keys) {
    for(int& k:keys) k=normalize(k);
    std::sort(keys.begin(),keys.end(),[](int a,int b){int p=priority(a),q=priority(b);if(p!=q)return p<q;const bool fa=a>=VK_F1&&a<=VK_F24,fb=b>=VK_F1&&b<=VK_F24;if(fa!=fb)return fa;return a<b;});
    keys.erase(std::unique(keys.begin(),keys.end()),keys.end());
    return keys;
}
bool ChordEngine::valid(const Chord& keys) {
    auto c=canonical(keys);
    return !c.empty()&&c.size()<=3&&std::all_of(c.begin(),c.end(),allowed)&&
        std::any_of(c.begin(),c.end(),[](int k){return priority(k)==4;});
}
bool ChordEngine::conflicts(const Chord& a,const Chord& b) {
    if(a.empty()||b.empty()) return false;
    auto x=canonical(a),y=canonical(b);
    return subset(x,y)||subset(y,x);
}
QString ChordEngine::text(const Chord& keys) {
    if(keys.empty()) return QStringLiteral("—");
    QStringList names; for(int k:canonical(keys)) names<<label(k);
    return names.join(QStringLiteral(" + "));
}
QJsonArray ChordEngine::toJson(const Chord& keys) {
    QJsonArray a; if(valid(keys)) for(int k:canonical(keys)) a.append(k);
    return a;
}
ChordEngine::Chord ChordEngine::fromJson(const QJsonValue& value) {
    if(!value.isArray()) return {};
    const auto a=value.toArray(); if(a.size()>3) return {};
    Chord out; for(const auto& v:a) {
        if(!v.isDouble()) return {};
        double k=v.toDouble();
        if(!std::isfinite(k)||k<1||k>255||std::floor(k)!=k) return {};
        out.push_back(static_cast<int>(k));
    }
    auto c=canonical(out);
    return valid(c)?c:Chord{};
}
bool ChordEngine::assign(int action,Chord keys) {
    if(keys.empty()){bindings_.erase(action);return true;}
    keys=canonical(std::move(keys));
    if(!valid(keys)) return false;
    for(const auto& [id,state]:bindings_) if(id!=action&&conflicts(keys,state.keys)) return false;
    bindings_[action]={std::move(keys),false};
    return true;
}
ChordEngine::Chord ChordEngine::binding(int action)const{
    auto it=bindings_.find(action); return it==bindings_.end()?Chord{}:it->second.keys;
}
std::vector<int> ChordEngine::sample(const std::function<bool(int)>& down,bool suppressed){
    // No polling while the dock is recording or typing. Re-arm only on an observed release.
    if(suppressed){for(auto& [id,state]:bindings_)state.armed=false;return {};}
    // Read each explicitly assigned VK at most once.
    std::map<int,bool> snapshot;
    for(const auto& [id,state]:bindings_) for(int k:state.keys)
        if(snapshot.find(k)==snapshot.end()) snapshot.emplace(k,down(k));
    std::vector<int> fired;
    for(auto& [id,state]:bindings_){
        bool any=false,all=true;
        for(int k:state.keys){any=any||snapshot.at(k);all=all&&snapshot.at(k);}
        if(!any){state.armed=true;continue;}
        if(all&&state.armed){fired.push_back(id);state.armed=false;}
    }
    // Shared-prefix chords can coexist, but an ambiguous simultaneous completion never fires both.
    std::vector<bool> ambiguous(fired.size(),false);
    for(size_t i=0;i<fired.size();++i)for(size_t j=i+1;j<fired.size();++j){const auto& a=bindings_.at(fired[i]).keys;const auto& b=bindings_.at(fired[j]).keys;for(int k:a)if(std::find(b.begin(),b.end(),k)!=b.end()){ambiguous[i]=ambiguous[j]=true;break;}}
    std::vector<int> safe;for(size_t i=0;i<fired.size();++i)if(!ambiguous[i])safe.push_back(fired[i]);
    return safe;
}
std::vector<int> ChordEngine::poll(bool suppressed){
    return sample([](int k){const auto pressed=[](int vk){return (GetAsyncKeyState(vk)&0x8000)!=0;};return k==VK_LWIN?(pressed(VK_LWIN)||pressed(VK_RWIN)):pressed(k);},suppressed);
}
