#include "app/local_number_normalizer.h"
#include <QRegularExpression>
#include <QHash>
#include <QStringList>
#include <optional>
#ifdef FV_PARSE_MEMO
#include "module/work.h"
#endif

namespace forevertas::language {
namespace {
using Opt = std::optional<int>;
const QStringList units = QStringLiteral("zero one two three four five six seven eight nine ten eleven twelve thirteen fourteen fifteen sixteen seventeen eighteen nineteen").split(' ');
const QStringList tens = QStringLiteral("twenty thirty forty fifty sixty seventy eighty ninety").split(' ');
const QStringList ordinals = QStringLiteral("first second third fourth fifth sixth seventh eighth ninth tenth eleventh twelfth thirteenth fourteenth fifteenth sixteenth seventeenth eighteenth nineteenth twentieth").split(' ');
QString suffix(int n) { if(n%100>=11 && n%100<=13)return "th";return n%10==1?"st":n%10==2?"nd":n%10==3?"rd":"th"; }
Opt under100(const QStringList &w) {
    if(w.isEmpty() || w.size()>2)return {};
    int u=int(units.indexOf(w[0])),t=int(tens.indexOf(w[0]));
    if(w.size()==1 && u>=0)return u;
    if(t<0)return {};
    if(w.size()==1)return (t+2)*10;
    auto d=int(units.indexOf(w[1])); if(d<1 || d>9)return {}; return (t+2)*10+d;
}
Opt under1000(QStringList w){
    if(w.size()<2 || w[1]!="hundred")return under100(w);
    const int d=int(units.indexOf(w[0])); if(d<1 || d>9)return {};
    w=w.mid(2); if(w.isEmpty())return d*100;
    if(w.first()=="and")w.removeFirst();
    auto tail=under100(w);if(!tail||*tail==0)return {};return d*100+*tail;
}
Opt cardinal(const QStringList &w){
    const int split=int(w.indexOf("thousand"));
    if(split<0)return under1000(w);
    auto high=under1000(w.mid(0,split)); if(!high||!*high)return {};
    auto rem=w.mid(split+1);if(rem.isEmpty())return *high*1000;
    if(rem.first()=="and")rem.removeFirst();
    auto low=under1000(rem);if(!low||!*low)return {};return *high*1000+*low;
}
int digit(const QString& w){ const int n=int(units.indexOf(w)); if(n>=0 && n<=9)return n;return w=="oh"?0:w.size()==1 && w[0].isDigit()?w[0].digitValue():-1; }
bool numerical(const QString&w){
    // The first letters of the number words below: most words are none of them.
    if(w.size()<3 || w.size()>9 || !QLatin1String("zotfsenh").contains(w[0]))return false;
    return units.contains(w)||tens.contains(w)||w=="hundred"||w=="thousand";}
QString numAt(const QStringList&w, int &i){
    const int start=i;
    int j=i;
    QString val;
    if(w[j].size()<10 && !w[j].isEmpty() && w[j].front().isDigit()){
        bool ok=false;w[j].toInt(&ok);if(!ok)return {};val=w[j++];
    }else{
        while(j<w.size() && (numerical(w[j]) ||
             (w[j]=="and" && j>start && (w[j-1]=="hundred"||w[j-1]=="thousand") && j+1<w.size()&&numerical(w[j+1]))))++j;
        if(j==start && w[start]!="point")return {};
        if(j==start)val="0";
        else {auto n=cardinal(w.mid(start,j-start));if(!n){i=j;return w.mid(start,j-start).join(' ');} val=QString::number(*n);}
    }
    if(j<w.size() && w[j]=="point"){
        int k=j+1;QString fractional;
        while(k<w.size()&&digit(w[k])>=0){fractional+=QString::number(digit(w[k++]));}
        if(!fractional.isEmpty()&&fractional.size()<=6){val+="."+fractional;j=k;}
    }
    i=j;return val;
}
void phrase(QString &v, const char* pat, const QString& rep) {
    thread_local QHash<QString,QRegularExpression> fixed;
    const auto key=QString::fromLatin1(pat);auto it=fixed.constFind(key);
    if(it==fixed.constEnd()){QRegularExpression expr(key);expr.optimize();it=fixed.insert(key,expr);}
    v.replace(*it,rep);
}
}
static QString NormalizeSpokenUncached(const QString& input){
    if(input.size()>1200 || input.contains('\n')||input.contains('\r')||input.contains(QChar::Null))return input;
    QString s=input.simplified().toLower();
    s.replace(QChar(0x2019),u'\'');
    // Skip a normalization regex when a literal required by it is absent.
    static const QRegularExpression requested(R"(^(?:would you|can you|could you|please |i(?:'d| would) like|i want|i need))");
    if(s.contains(QLatin1String(" for ")) && requested.match(s).hasMatch())phrase(s,R"((?:,? for me|,? for us)([?!.]?)$)","\\1");
    if (s.startsWith(QLatin1String("let's ")))
        phrase(s,R"(^let's )","");
    phrase(s,R"(^(?:(?:hey|okay|ok|well|um|uh)[, ]+|(?:could|can|would) you (?:please )?|please |i(?:'d| would) like (?:you )?to |i (?:want|need) (?:you )?to )+)","");
    if (s.endsWith(u'?') || s.endsWith(u'!') || s.endsWith(u'.'))
        phrase(s,R"((?:[, ]+(?:please|thanks|thank you))?[?!.]+$)","");
    if (s.endsWith(QLatin1String("please")) || s.endsWith(QLatin1String("thanks")) || s.endsWith(QLatin1String("thank you")))
        phrase(s,R"([, ]+(?:please|thanks|thank you)$)","");
    s=s.simplified();
    // ASR sentence punctuation may fall between parts of a noun phrase.
    // Do not reinterpret a digit comma digit, an unknown numeric format.
    if (s.contains(u','))
        phrase(s,R"((?<=[a-z]),(?= [a-z]))","");
    // Protect literal names and labels: a tab called "One More" stays "one more".
    static const QRegularExpression names(R"(^(?:rename .*? to |(?:save|export) .*? as |(?:name|call) (?:this |the )?(?:tab|tas) |(?:switch|go) to the .+ tab$))");
    if(names.match(s).hasMatch())return s;
    // Courtesy and conversational framing are removable only outside literal
    // names; do not strip a directional phrase such as "from now to 5s".
    phrase(s,R"(^(?:(?:go ahead (?:and |with )?|(?:alright|all right|sure|hey forevertas)[, ]+|would it be possible to |(?:can|could) we |let us |let's )))","");
    phrase(s,R"((?:,? for (?:me|us)|,? please|,? right now| now)$)","");
    s=s.simplified();
    if (s.contains(QLatin1String("c p"))) phrase(s,R"(\b(?:c p u|c pu)\b)","cpu");
    if (s.contains(QLatin1String("g p u"))) phrase(s,R"(\bg p u\b)","gpu");
    if (s.contains(QLatin1String("check")))
        phrase(s,R"(\bcheck[ -]point\b)","checkpoint");
    // "a tenth of a second" ("two tenths" waits: the shift frame does not read "back" yet).
    if (s.contains(QLatin1String("tenth")))
        phrase(s,R"(\b(?:a|one) tenth of (?:a|one) second\b)","0.1 seconds");
    // Playback rates said in words.
    if (s.contains(QLatin1String("speed")))
        phrase(s,R"(\b(?:double|twice the) speed\b)","2x speed");
    if (s.contains(QLatin1String("twice")))
        phrase(s,R"(\b(?:at )?twice as fast\b)","at 2x speed");
    if (s.contains(QLatin1String("quarter")))
        phrase(s,R"(\b(?:a )?quarter speed\b)","0.25x speed");
    if (s.contains(QLatin1String("single")))
        phrase(s,R"(\b(?:a )?single (tick|frame|second)\b)","1 \\1");
    if (s.contains(QLatin1String("half")))
        phrase(s,R"(\bhalf (?:speed|as fast)\b)","0.5x speed");
    phrase(s,R"(\b(?:a|an) (millisecond|second|minute|hour|tick)\b)","1 \\1");
    if (s.contains(QLatin1String("thousand")))
        phrase(s,R"(\b(?:a|one) thousand(?=\s+(?:attempts|iterations|trials)\b))","1000");
    // A compact hundredths reading is a time ONLY in a whole timeline seek.
    static const QRegularExpression centis(R"(^(go to|go at|jump to|seek to|skip to) ([a-z -]+?) (twenty|thirty|forty|fifty|sixty|seventy|eighty|ninety)(?: (one|two|three|four|five|six|seven|eight|nine))?(?: seconds?)?$)");
    // Not after "hundred" / "thousand": "go to one hundred fifty" is 150 seconds, not 100.50.
    static const QRegularExpression compound(R"(\b(?:hundred|thousand)$)");
    if(auto m=centis.match(s);m.hasMatch() && !compound.match(m.captured(2)).hasMatch()){
        auto a=cardinal(m.captured(2).split(' ',Qt::SkipEmptyParts)); auto b=cardinal((m.captured(3)+" "+m.captured(4)).simplified().split(' '));
        if(a&&b&&*a>0)s=m.captured(1)+" "+QString::number(*a+*b/100.,'g',12)+" seconds";
    }
    // A hyphen between English number words is not a minus sign.
    static const QRegularExpression wordHyphen(R"((?<=\p{L})-(?=\p{L}))");
    if (s.contains(u'-')) s.replace(wordHyphen," ");
    // A named target is an object before its distance is a number. Keep
    // "point point three" = a Point at 0.3 m, not a Box at 0.3 m.
    if (s.contains(QLatin1String("point")))
        phrase(s,R"(^(?:make (?:it|this|that)|(?:set|change) (?:it|the target|my target) to|(?:my|the|our) target (?:must|should|needs to) be) (?:a |the )?(?:target )?point (?=\S))","place a point ");
    QStringList w=s.split(' ',Qt::SkipEmptyParts),out;
    for(int i=0;i<w.size();){
        // The named geometry ("the target point five metres ahead") is not
        // the decimal "point five". Keep genuine numeric "point five" intact.
        if (w[i]=="point" && i>0 && i+1<w.size()) {
            const auto prior=w[i-1];
            const bool named=prior=="the" || prior=="a" || prior=="my" || prior=="our" ||
                             prior=="selected" || prior=="current" ||
                             ((prior=="that" || prior=="this") &&
                              (s.startsWith("change to point") || s.startsWith("switch to point") ||
                               s.startsWith("change to the point") || s.startsWith("switch to the point")));
            const bool placement=w.contains("put") || w.contains("place") || w.contains("position") || w.contains("move") ||
                                 w.contains("shift") || w.contains("nudge") || w.contains("set");
            const bool spatial=w.contains("car") || w.contains("ahead") || w.contains("behind") || w.contains("meters") ||
                               w.contains("metres") || w.contains("meter") || w.contains("metre") || w.contains("m");
            if(prior=="target" || (named && placement && spatial)) {out<<w[i++];continue;}
        }

        if(w[i]=="one" && i>0 &&
           QStringList{"that","this","other","another","same","the","previous","next"}.contains(w[i-1])) {
            out<<w[i++];continue; // a referential pronoun, not the digit 1
        }
        const int start=i; auto v=numAt(w,i); if(i>start){out<<v;continue;}
        const int ord=int(ordinals.indexOf(w[i]));
        if(ord>=0 && !(i>0 && w[i-1]=="guided") && i+1<w.size() && QStringList{"pass","modifier","checkpoint","tab","run","result","option","input","slot"}.contains(w[i+1])){
            out<<QString::number(ord+1)+suffix(ord+1);++i;continue;
        }
        out<<w[i++];
    }
    s=out.join(' ');
    if(s.contains("input"))
        phrase(s,R"(^(?:go|jump|skip|seek|scrub|navigate|take me) (?:to |at )?(?:the )?(?:very last|final|very final|latest|last) (?:input|control) (?:change|event)$|^(?:go|jump|skip|seek|scrub|navigate|take me) (?:to |at )?(?:the )?(?:very last|final|very final|latest) input$)","go to the last input");
    // Compose the whole quantity before frame/intent grammars split an AND.
    // Includes both placements of the unit and mixed numbers in window endpoints.
    if(s.contains("half") || s.contains("quarter") || s.contains("tenth")){
        static const QRegularExpression mixed(R"(\b(\d+(?:\.\d+)?)\s+(?:(milliseconds?|seconds?|minutes?|hours?|msecs?|secs?|mins?|ms|s) )?and (?:a |1 )?(half|quarter|3 quarters|[1-9] tenths?)\b)");
        for(int i=0;i<16;++i){
            const auto m=mixed.match(s); if(!m.hasMatch())break;
            const auto f=m.captured(3);const double part=f=="half"?.5:f=="quarter"?.25:f=="3 quarters"?.75:f.left(1).toInt()/10.;
            auto value=QString::number(m.captured(1).toDouble()+part,'g',12);
            if(!m.captured(2).isEmpty())value+=" "+m.captured(2);
            s.replace(m.capturedStart(),m.capturedLength(),value);
        }
        phrase(s,R"(\b3 quarters(?: of)? (?:1 )?(milliseconds?|seconds?|minutes?|hours?)\b)","0.75 \\1");
        phrase(s,R"(\b(?:a |1 )?quarter(?: of)? (?:1 )?(milliseconds?|seconds?|minutes?|hours?)\b)","0.25 \\1");
        phrase(s,R"(\b(?:a |1 )?half(?: of)? (?:1 )?(milliseconds?|seconds?|minutes?|hours?)\b)","0.5 \\1");
    }
    // Native restart periods are whole seconds. A decimal minute/hour can
    // be represented exactly; never silently truncate a fractional second.
    if(s.contains("restart")){
        static const QRegularExpression period(R"(^(restart (?:the search )?(?:every|each)|(?:set |enable )?(?:auto|automatic) restarts? (?:every|after)) (\d{1,5}\.\d{1,6}) (seconds?|minutes?|hours?)$)");
        if(const auto m=period.match(s);m.hasMatch()){
            const auto v=m.captured(2),u=m.captured(3);const auto parts=v.split('.');
            qint64 den=1;for(int j=0;j<parts[1].size();++j)den*=10;
            const qint64 num=(parts[0].toLongLong()*den+parts[1].toLongLong())*(u.startsWith('h')?3600:u.startsWith('m')?60:1);
            if(num%den==0 && num/den>=10 && num/den<360000)s="restart the search every "+QString::number(num/den)+" seconds";
        }
    }
    if (s.contains(QLatin1String("minus ")))
        phrase(s,R"(\bminus ([0-9]))","-\\1");
    if (s.contains(QLatin1String(" times ")) && s.contains(QLatin1String("speed")))
        phrase(s,R"(\b([0-9]+(?:\.[0-9]+)?) times (?:the )?(?:normal )?speed\b)","\\1x speed");
    if (s.contains(QLatin1String("plus ")))
        phrase(s,R"(\bplus ([0-9]))","+\\1");
    phrase(s,R"(^(?:go (?:to|at)|take me to|jump to|seek(?: to)?|skip to|back to) (?:the )?(?:start|beginning|zero|0)(?: (?:of (?:the )?(?:race|replay|run)|seconds?))?$)","go to 0 seconds");
    if(s.contains("tab"))
        { phrase(s,R"(^(?:go )?1 tab to the right$)","next tab");
          phrase(s,R"(^(?:go )?1 tab to the left$)","previous tab"); }
    if(s.contains("upright")||s.contains("upside down")||s.contains("inverted"))
        phrase(s,R"(^(?:keep|make) (?:the |my )?car (upright|upside down|inverted|right side up)$)","the car must be \\1");
    // Conversational slots are grounded only when their object and operation
    // are explicit. In particular "time frame" means the input-change window
    // here, never the finish-time target, and "one more" is relative navigation.
    if(s.contains("between")){
        phrase(s,R"(^(?:and )?(?:(?:set|change|adjust|limit) )?(?:(?:the|my|our) )?(?:input (?:modifications|passes|changes)|pass window|time ?frame) (?:(?:to|should|must) be |to )?between (\d+(?:\.\d+)?)\s*(?:seconds?|secs?|s)? and (\d+(?:\.\d+)?)\s*(?:seconds?|secs?|s)?$)","set the pass window from \\1 seconds to \\2 seconds");
    }
    if(s.contains("condition") || s.contains("constraint")){
        phrase(s,R"(^(?:set|change|adjust) (?:(?:the|my) )?(?:conditions?|constraints?) to (?:(?:the|my) )?car (?:to be |being )?(above|below|over|under|at least|at most) ([xyz]) (-?\d+(?:\.\d+)?)$)","the car must be \\1 \\2 \\3");
    }
    if(s.contains("target back to"))
        phrase(s,R"(^(change|set|switch) ((?:the |my )?target) back to )","\\1 \\2 to ");
    if(s.contains("coordinate"))
        phrase(s,R"((^| and )(?:the |my )?car's ([xyz]) coordinate (?:must|should|has to) be (above|below|over|under|at least|at most) (-?\d+(?:\.\d+)?)$)","\\1set a condition that \\2 is \\3 \\4");
    if(s.contains(" more ") && (s.startsWith("go ")||s.startsWith("skip ")))
        phrase(s,R"(^(go|skip) (back|forward) (\d+(?:\.\d+)?) more (milliseconds?|seconds?|minutes?)$)","\\1 \\2 \\3 \\4");
    return s;
}

#ifdef FV_PARSE_MEMO
static QHash<QString, QString> &NumberNormalizationMemo() {
    static thread_local QHash<QString, QString> memo;
    return memo;
}

void ClearNumberNormalizationMemo() { NumberNormalizationMemo().clear(); }
#endif

QString NormalizeSpoken(const QString &input) {
#ifdef FV_PARSE_MEMO
    if (input.size() <= 1200) {
        auto &memo = NumberNormalizationMemo();
        if (const auto found = memo.constFind(input); found != memo.cend()) return found.value();
        if (fvoice::OutOfWork()) return input;
        const auto result = NormalizeSpokenUncached(input);
        if (memo.size() < 512) memo.insert(input, result);
        return result;
    }
#endif
    return NormalizeSpokenUncached(input);
}

}
