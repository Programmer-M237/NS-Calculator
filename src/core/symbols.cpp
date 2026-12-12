#include "symbols.h"

namespace {

QStringList makeSymbolList()
{
    const QString characters = QString::fromUtf8(
        R"symbols(0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz!"#$%&'()*+,-./:;ą<=>?@[\]^_`{|}~ÇÜéâäàåçêëèïîìÄÅÉæÆôöòûùÿÖĊø£Ø˟ƒáíóúñÑ¿₯₰½₱¡«»ÁÂÀ©¢¥ãÃ¤ðÐÊËÈͼÍÎÏ¦ÌÓċßÔÒõÕµþÞÚÛÙýÝ¯ͽĀāĂăĄČčĎďĐđĒēĔĕĖėĘęĚěĜĝĞğĠġĢģĤĥĦħĨĩĪīĬĭĮįİĴĵĶķĸĹĺĻļĽľĿŀŁłŃńŅņŇňŉŊŋŌōŎŏŐőŒœŔŕŖŗŘřŚśŜŝŞşŠšŢţŤťŦŧŨũŪūŬŭŮůŰűŲųŴŵŶŷŸŹźŻżŽžΓƀƁƂƃΔƅƆƇƈƉƊƋƌΘƎƏƐƑƤƓƔƕƖƗƘƙƚƛƜƝƞƟƠơƢƣƥΞΠƨƩƪƫƬƭƮƯưƱƲƳƴƵƶΣƸƹƺƻΪΨƾƿΦǁǂΫǍǎǏǐǑǒǓǔǕǖǗǘǙǚǛǜǝǞǟǠǡǢǣǤǥǦǧǨǩǪǫǬǭǮǯǰǴǵǶǷǸǹǺǻǼǽǾǿȀȁȂȃȄȅȆȇȈȉȊȋȌȍȎȏȐȑȒȓȔȕȖȗȘșȚțάȝȞȟȠȡήέȤȥȦȧȨȩȪȫȬȭȮȯȰȱȲȳȴȵȷȸȹȺȻȼȽȾȿɀίɂɃɄɅɆɇɈɉɊɋɌɍɎɏɐΰɒɓɔɕɖɗɘəɚɛɜɝɞɟɠδɢβɤɥɦɧɨζηɫɬɭɮεɰɱɲɳɴɵɶɷɸɹɺɻɼɽɾɿʀʁʂʃʄʅʆʇʈʉʊθʌʍʎλʐʑʒʓκʕʖʗʘʙʚʛʜʝʞʟʠʡʢ₲₳ʮͻ₴₶₸₹₺₻₼₾₿μξπ∂∆∫▲►◄▼ͱ♀♂ͶͷςφψωϊϋόύώϏϐϑϔϕϖϗϘЌϚЊϝϞЉϠЃϢЄϤЋϦϧϪϫϬЂϮϯϰϴϵ϶ϷϸϻϼϽϾϿЀЁЍЎЏБГДЖЛПФЦЧШЩЪЭЮЯфѠѢѤѦѨѪѬѮѰѲѶѺѼѾѿҀ҂҈ҊҐҒҔҖҠҤҦҨҰҴҸҼӁӃӇӘӚӜӞӢӤӦӪӬӮӴӺӾԂԄԆԎԒԔԖԘԠԬԲԳԴԵՁԷԸԹԺԻԽԾԿՀՂՃՅՆՇՈՊՋՎՑՔՖբէըթխծկձճչջտվփ֍֏בש؆۝؉؊؏۞۩ᴂᴔᴝᴟᴥᵫᵯᵰᵺᶋ†‡‰‽₠₡₢₤₦₩₪€₮☺☻♠♣♥♦♪♫♯ⱥⱦⱷꜬꜵꜷꜺꜼꝊꝏꝔꝘꝙꝜꝞꝠꝢꝨꝭꝷꝽꝾꞗꞚꞜꞞꞠꞡꞢꞨꟿ⃝⌘⏀⏃⊕⊖⊗⊘⊞⊠⊿◉☀☁☂☃★☎☗⚽♻⚾❖✿〶〄〠৳※⏆⁂⇦⇧⇨⇩∀⊄⊅∮←↑→↓↔↖↗↘↙⇄⇅⇐⇒⇔〈〉⤴⤵♨⚠◊௹ↈↀ⸎⸿⸔⸕⸖Ꜷשׁ⌫÷⊡⊾⊛⌚⌛⌨⌦⌧⌬⌲⌸⌹⌺⌻⍃⍄⍒⍝⍫⍬⍯⍰⎈⎄⎅⎆⎙⏰⏣⏥♋♈♍♎♏♐♑♒♓♔♕♖♗♘♙♉♇♆♅♃☹☪☕☄☣☢☠☑☒☿⚑⚀⚁⚂⚃⚄⚅⚛⛄⛑⛪❎✥⛵⛲✉❡☊☋☈⚣⚢⚥⚖⛷⛟⛔⛺)symbols");

    QStringList symbols;
    const QVector<uint> codePoints = characters.toUcs4();
    symbols.reserve(codePoints.size());
    for (uint codePoint : codePoints) {
        const char32_t symbolCodePoint = static_cast<char32_t>(codePoint);
        symbols.append(QString::fromUcs4(&symbolCodePoint, 1));
    }
    return symbols;
}

} // namespace

const QStringList symbol = makeSymbolList();

std::optional<QString> get_symbol(int index)
{
    if (index < 0 || index >= symbol.size())
        return std::nullopt;
    return symbol.at(index);
}

bool isCombiningCategory(int index)
{
    const auto glyph = get_symbol(index);
    if (!glyph || glyph->isEmpty())
        return false;
    const QChar::Category category = glyph->at(0).category();
    return category == QChar::Mark_NonSpacing
           || category == QChar::Mark_SpacingCombining
           || category == QChar::Mark_Enclosing;
}

bool isFormatCategory(int index)
{
    const auto glyph = get_symbol(index);
    return glyph && !glyph->isEmpty()
           && glyph->at(0).category() == QChar::Other_Format;
}

bool isCombiningOrFormat(int index)
{
    return isCombiningCategory(index) || isFormatCategory(index);
}

QString glyphForDisplay(int index)
{
    const auto glyph = get_symbol(index);
    if (!glyph)
        return QString();
    return isCombiningOrFormat(index)
        ? QString(QChar(0x25CC)) + *glyph
        : *glyph;
}
