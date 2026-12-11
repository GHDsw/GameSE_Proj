#pragma once

#include "Combat.h"

#include <span>
#include <string_view>

namespace wuxia::combat
{
enum class MartialArtElement { None, Wood, Fire, Earth, Metal, Water };

struct NamedMove
{
    char key;
    std::wstring_view name;
};

struct TrainingArt
{
    Weapon weapon = Weapon::Sword;
    std::wstring_view name;
    std::array<float, 3> guideColor{};
    std::span<const NamedMove> moves;
    MartialArtElement element = MartialArtElement::None;
};

struct TrainingSchool
{
    std::wstring_view name;
    TrainingArt art{};
};

// These names are sourced. Key, affinity, attack form, and guide color are training assignments.
// https://s.bailushuyuan.org/novel/traditional/chapters/42
inline constexpr NamedMove TaijiMoves[]{
    {'I', L"대괴성"}, {'N', L"연자초수"}, {'U', L"삼환투월"}, {'K', L"지남침"}
};
// https://www.kanunu8.com/book6/xajianghu/50139.html
inline constexpr NamedMove HuashanMoves[]{
    {'I', L"백홍관일"}, {'N', L"유봉래의"}, {'U', L"금안횡공"}, {'J', L"절검식"}
};
// https://blog.udn.com/article/article_print.jsp?f_ART_ID=2930932&f_CODE=1789092787369&uid=hsw1976
inline constexpr NamedMove QingchengMoves[]{
    {'I', L"홍비명명"}, {'J', L"송도여뢰"}, {'M', L"벽연등교"}
};
// https://novel.naver.com/best/detail?novelId=1214667&volumeNo=46
inline constexpr NamedMove DiancangMoves[]{
    {'I', L"후예사일"}, {'M', L"구곡전척"}
};
// https://namu.moe/w/군림천하/무공
inline constexpr NamedMove ZhongnanMoves[]{
    {'I', L"천하앙시"}, {'M', L"천하수조"}, {'J', L"천하도사"}, {'N', L"천하도도"}, {'K', L"천하무궁"}
};
// https://jinyongx.com/data/123.html
inline constexpr NamedMove BeggarMoves[]{
    {'O', L"발구조천"}, {',', L"악구란로"}, {'L', L"천하무구"}
};
// https://novel.naver.com/best/detail?novelId=1223321&volumeNo=17
inline constexpr NamedMove PengMoves[]{
    {'J', L"뇌전격"}
};
// https://epreview.yes24.com/preview/viewer/viewer.html?dm=yes24.com&ebookcode=160090
// 해저발침 uses the same source as ZhongnanMoves.
inline constexpr NamedMove HainanMoves[]{
    {'I', L"해저발침"}, {'J', L"대해참경"}, {'N', L"해랑격암"}
};
// https://www.hetubook.com/book2/46/1065.html
inline constexpr NamedMove GumuMoves[]{
    {'I', L"소원예국"}, {'U', L"전촉야화"}, {'N', L"천창연구"}, {'M', L"죽렴임지"}
};

inline constexpr TrainingSchool TrainingSchools[]{
    {L"소속 없음"},
    {L"소림파"},
    {L"무당파", {Weapon::Sword, L"태극검", {0.70f, 0.83f, 1.0f}, TaijiMoves}},
    {L"화산파", {Weapon::Sword, L"화산검법", {1.0f, 0.48f, 0.69f}, HuashanMoves}},
    {L"청성파", {Weapon::Sword, L"송풍검법", {0.43f, 0.96f, 0.58f}, QingchengMoves}},
    {L"곤륜파"}, {L"아미파"}, {L"공동파"},
    {L"점창파", {Weapon::Sword, L"사일검법", {1.0f, 0.83f, 0.35f}, DiancangMoves}},
    {L"종남파", {Weapon::Sword, L"천하삼십육검", {0.83f, 0.74f, 1.0f}, ZhongnanMoves}},
    {L"개방", {Weapon::Staff, L"타구봉법", {0.78f, 0.87f, 0.36f}, BeggarMoves}},
    {L"남궁세가"},
    {L"하북팽가", {Weapon::Saber, L"혼원벽력도", {0.54f, 0.69f, 1.0f}, PengMoves}},
    {L"사천당가"}, {L"제갈세가"}, {L"모용세가"}, {L"천마신교"},
    {L"해남파", {Weapon::Sword, L"남해삼십육검", {0.32f, 0.85f, 1.0f}, HainanMoves}},
    {L"천산파"}, {L"전진교"},
    {L"고묘파", {Weapon::Sword, L"옥녀소심검", {0.94f, 0.86f, 1.0f}, GumuMoves}},
    {L"숭산파"}, {L"태산파"}, {L"형산파(衡山)"}, {L"항산파(恒山)"},
    {L"양가"}, {L"산동악가"}, {L"황보세가"}, {L"진주언가"}, {L"서문세가"},
    {L"사마세가"}, {L"단목세가"}, {L"독고세가"}, {L"공손세가"}, {L"백리세가"},
    {L"명교"}, {L"오독교"}, {L"혈교"}, {L"백련교"}, {L"독곡"}, {L"하오문"},
    {L"녹림"}, {L"장강수로채"}, {L"북해빙궁"}, {L"포달랍궁"}, {L"설산파"}, {L"모산파"}, {L"살막"}
};

inline const TrainingArt* FindTrainingArt(const TrainingSchool& school, Weapon weapon)
{
    return !school.art.moves.empty() && school.art.weapon == weapon ? &school.art : nullptr;
}

inline std::wstring_view FindNamedMove(const TrainingArt* art, char key)
{
    if (art)
        for (const auto& move : art->moves)
            if (move.key == key) return move.name;
    return {};
}
}
