#pragma once

#include "Combat.h"

#include <algorithm>
#include <span>
#include <string_view>

namespace wuxia::combat
{
enum class MartialArtElement { None, Wood, Fire, Earth, Metal, Water };
enum class ArtKind { Attack, Inner, Movement, Defense, Formation };

struct NamedMove
{
    char key;
    std::wstring_view name;
    bool original = false;
};

struct TrainingArt
{
    Weapon weapon = Weapon::Sword;
    std::wstring_view name;
    std::span<const NamedMove> moves;
    Affinity affinity = Affinity::Quick;
    MartialArtElement element = MartialArtElement::None;
    ArtKind kind = ArtKind::Attack;
    std::wstring_view role{};
    bool original = false;
};

struct TrainingSchool
{
    std::wstring_view name;
    std::span<const TrainingArt> arts{};
};

// The key selects a combat profile and attack form. The move's identity is
// independent of that profile, and its affinity comes from the parent art.
// The last field marks original training names.
inline constexpr NamedMove ShaolinMoves[]{
    {'O', L"진산곤", true}, {'L', L"복호곤", true}, {',', L"회신곤", true},
    {'L', L"나한진지", true}, {'O', L"금강하곤", true},
    {',', L"회륜복마", true}, {'L', L"산문천추", true}
};
// https://s.bailushuyuan.org/novel/traditional/chapters/42
// 복보횡소: 상하이중의약대 태극검 교본.
inline constexpr NamedMove TaijiMoves[]{
    {'I', L"대괴성"}, {'K', L"지남침"}, {'N', L"연자초수"}, {'U', L"삼환투월"},
    {'J', L"좌란소"}, {'.', L"우란소"}, {'P', L"복보횡소"}
};
// https://www.kanunu8.com/book6/xajianghu/50139.html
// 창송영객 and 무변낙목: 소오강호 초식 색인.
inline constexpr NamedMove HuashanMoves[]{
    {'I', L"백홍관일"}, {'J', L"절검식"}, {'N', L"유봉래의"}, {'U', L"금안횡공"},
    {'P', L"종고제명"}, {'K', L"창송영객"}, {'.', L"무변낙목"}
};
// https://blog.udn.com/article/article_print.jsp?f_ART_ID=2930932&f_CODE=1789092787369&uid=hsw1976
inline constexpr NamedMove QingchengMoves[]{
    {'I', L"홍비명명"}, {'J', L"송도여뢰"}, {'M', L"벽연등교"}, {'U', L"풍림횡검", true},
    {'K', L"송엽점검", true}, {'N', L"청송회참", true}, {';', L"취풍직검", true}
};
inline constexpr NamedMove KunlunMoves[]{
    {'U', L"회운참", true}, {'J', L"곤륜압정", true}, {'M', L"운개일선", true},
    {'I', L"설령점검", true}, {'P', L"백운횡참", true},
    {'K', L"파운직검", true}, {'.', L"설봉회검", true}
};
inline constexpr NamedMove EmeiMoves[]{
    {'I', L"유운점검", true}, {'J', L"낙월참", true}, {'N', L"회화검", true},
    {'U', L"화영횡검", true}, {'K', L"월하직검", true},
    {'.', L"연화회참", true}, {'M', L"낙화점검", true}
};
// https://novel.naver.com/best/detail?novelId=1214667&volumeNo=46
inline constexpr NamedMove DiancangMoves[]{
    {'I', L"후예사일"}, {'K', L"일선관일", true}, {'M', L"구곡전척"},
    {'U', L"회광횡절", true}, {';', L"장홍직검", true},
    {'P', L"일영회검", true}, {'I', L"낙일점검", true}
};
// https://namu.moe/w/군림천하/무공
inline constexpr NamedMove ZhongnanMoves[]{
    {'I', L"천하앙시"}, {'J', L"천하도사"}, {'M', L"천하수조"},
    {'N', L"천하도도"}, {'K', L"천하무궁"}, {'U', L"천하횡류", true}, {';', L"천하분류", true}
};
// https://jinyongx.com/data/123.html
inline constexpr NamedMove BeggarMoves[]{
    {'O', L"발구조천"}, {'L', L"천하무구"}, {',', L"악구란로"},
    {'O', L"봉타구두"}, {'L', L"압견구배"}, {',', L"사타구배"}, {',', L"반절구둔"}
};
// https://novel.naver.com/best/detail?novelId=1198404&volumeNo=89
inline constexpr NamedMove NangongMoves[]{
    {'I', L"창궁일섬", true}, {'J', L"천자일노"}, {'N', L"독패창궁"},
    {'K', L"황극직검", true}, {'U', L"제왕횡참", true}
};
// https://novel.naver.com/best/detail?novelId=1223321&volumeNo=17
inline constexpr NamedMove PengMoves[]{
    {'U', L"쇄뢰참", true}, {'J', L"뇌전격"}, {'N', L"회뢰참", true},
    {'P', L"진뢰횡도", true}, {'.', L"벽력단참", true}
};
// https://epreview.yes24.com/preview/viewer/viewer.html?dm=yes24.com&ebookcode=160090
// 해저발침 uses the same source as ZhongnanMoves.
inline constexpr NamedMove HainanMoves[]{
    {'I', L"해저발침"}, {'J', L"대해참경"}, {'N', L"해랑격암"},
    {'K', L"파랑직검", true}, {'U', L"회조횡참", true}
};
// https://www.hetubook.com/book2/46/1065.html
// 화전월하: 옥녀소심검 초식 색인.
inline constexpr NamedMove GumuMoves[]{
    {'I', L"소원예국"}, {'K', L"죽렴임지"}, {'N', L"천창연구"},
    {'U', L"전촉야화"}, {'P', L"화전월하"}
};
// 양가이화이십사식창, 경조공보 (1919). See the martial arts source catalog.
inline constexpr NamedMove YangMoves[]{
    {'I', L"일하애수"}, {'L', L"전란파철"}, {'M', L"일진일퇴"},
    {'K', L"파란중수"}, {',', L"육봉육폐"}
};
// https://d.namu.moe/w/시한부%20천재가%20살아남는%20법/무공
inline constexpr NamedMove YueMoves[]{
    {'I', L"직창일섬", true}, {'L', L"장군호뢰"}, {'M', L"불쇠충정"},
    {'K', L"파진직창", true}, {'O', L"진문횡창", true}
};

#include "TrainingLineages.inl"

inline constexpr TrainingSchool TrainingSchools[]{
    {L"소속 없음"},
    {L"소림파", ShaolinArts}, {L"무당파", WudangArts}, {L"화산파", HuashanArts},
    {L"청성파", QingchengArts}, {L"곤륜파", KunlunArts}, {L"아미파", EmeiArts}, {L"공동파", KongtongArts},
    {L"점창파", DiancangArts}, {L"종남파", ZhongnanArts}, {L"개방", BeggarArts},
    {L"남궁세가", NangongArts}, {L"하북팽가", PengArts},
    {L"사천당가", TangArts}, {L"제갈세가", ZhugeArts}, {L"모용세가", MurongArts}, {L"천마신교", HeavenlyDemonArts},
    {L"해남파", HainanArts}, {L"천산파", TianshanArts}, {L"전진교", QuanzhenArts},
    {L"고묘파", GumuArts}, {L"숭산파", SongshanArts}, {L"태산파", TaishanArts},
    {L"형산파(衡山)", HengshanArts}, {L"항산파(恒山)", NorthernHengshanArts},
    {L"양가", YangArts}, {L"산동악가", YueArts},
    {L"황보세가"}, {L"진주언가"}, {L"서문세가"},
    {L"사마세가"}, {L"단목세가"}, {L"독고세가"}, {L"공손세가"}, {L"백리세가"},
    {L"명교"}, {L"오독교"}, {L"혈교"}, {L"백련교"}, {L"독곡"}, {L"하오문"},
    {L"녹림"}, {L"장강수로채"}, {L"북해빙궁"}, {L"포달랍궁"}, {L"설산파", SnowMountainArts},
    {L"모산파", MaoshanArts}, {L"살막"}
};

inline bool HasCombatMoves(const TrainingArt& art, Weapon weapon)
{
    return art.kind == ArtKind::Attack && art.weapon == weapon && !art.moves.empty();
}

inline const TrainingArt* FindTrainingArt(const TrainingSchool& school, Weapon weapon)
{
    const auto art = std::find_if(school.arts.begin(), school.arts.end(),
        [weapon](const TrainingArt& candidate) { return HasCombatMoves(candidate, weapon); });
    return art == school.arts.end() ? nullptr : &*art;
}

struct TrainingSkill
{
    int technique = -1;
    const TrainingArt* art = nullptr;
    const NamedMove* move = nullptr;
    bool operator==(const TrainingSkill&) const = default;
};

using TrainingSkillset = std::array<TrainingSkill, std::tuple_size_v<decltype(Techniques)>>;

inline TrainingSkill NamedSkill(const TrainingArt& art, const NamedMove& move)
{
    const auto profile = std::find_if(Techniques.begin(), Techniques.end(),
        [&move](const Technique& technique) { return technique.key == move.key; });
    return profile == Techniques.end() ? TrainingSkill{}
        : TrainingSkill{static_cast<int>(profile - Techniques.begin()), &art, &move};
}

inline int SkillCombatSlot(TrainingSkill skill, Weapon weapon)
{
    if (skill.technique < 0 || static_cast<std::size_t>(skill.technique) >= Techniques.size()) return -1;
    const auto& technique = Techniques[skill.technique];
    if (!Supports(weapon, technique.form)) return -1;
    if (!skill.art) return skill.technique;
    if (skill.art->weapon != weapon || !skill.move || skill.move->key != technique.key) return -1;
    if (technique.affinity == skill.art->affinity) return skill.technique;
    for (std::size_t i = 0; i < Techniques.size(); ++i)
        if (Techniques[i].form == technique.form && Techniques[i].affinity == skill.art->affinity)
            return static_cast<int>(i);
    return -1;
}

inline bool CanEquipSkill(TrainingSkill skill, Weapon weapon)
{
    return SkillCombatSlot(skill, weapon) >= 0;
}

inline TrainingSkillset DefaultSkillset(Weapon weapon, const TrainingArt* art)
{
    TrainingSkillset slots{};
    for (std::size_t i = 0; i < Techniques.size(); ++i)
    {
        const TrainingSkill common{static_cast<int>(i)};
        if (CanEquipSkill(common, weapon)) slots[i] = common;
    }
    if (!art) return slots;
    for (const auto& move : art->moves)
    {
        const auto skill = NamedSkill(*art, move);
        if (!CanEquipSkill(skill, weapon)) continue;
        auto dest = slots.begin() + skill.technique;
        if (dest->art)
        {
            dest = std::find_if(slots.begin(), slots.end(), [](TrainingSkill item) { return item.technique < 0; });
            if (dest == slots.end())
                dest = std::find_if(slots.begin(), slots.end(), [](TrainingSkill item) { return !item.art; });
        }
        if (dest != slots.end()) *dest = skill;
    }
    return slots;
}
}
