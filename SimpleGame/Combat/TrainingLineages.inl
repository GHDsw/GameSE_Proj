// Included by TrainingArts.h inside wuxia::combat.
constexpr TrainingArt CombatArt(Weapon weapon, std::wstring_view name,
    std::span<const NamedMove> moves, Affinity affinity)
{
    return {weapon, name, moves, affinity};
}

constexpr TrainingArt PlannedArt(ArtKind kind, std::wstring_view name,
    std::wstring_view role, bool original = false)
{
    return {.name = name, .moves = {}, .kind = kind, .role = role, .original = original};
}

// 화산매화검법 and 이십사수매화검법 entries in the martial arts source catalog.
inline constexpr NamedMove PlumMoves[]{
    {'I', L"한매독방"}, {'U', L"매화노방"}, {'J', L"매화토염"}, {'N', L"매화접무"},
    {'K', L"매향침골"}, {'.', L"매화만천"}, {'P', L"만매쟁발"}
};
inline constexpr NamedMove SpiritSnakeMoves[]{
    {'O', L"사입서혈"}, {',', L"사행서찬"}, {'L', L"영사반신", true},
    {'O', L"탐로곤", true}, {',', L"회린곤", true}, {'L', L"복사쇄로", true},
    {',', L"영사반격", true}
};
inline constexpr NamedMove QuanzhenMoves[]{
    {'U', L"장범거도"}, {'I', L"유로불시"}, {'J', L"현문횡검", true},
    {'K', L"정양직검", true}, {'N', L"귀원회검", true}
};

inline constexpr TrainingArt ShaolinArts[]{
    CombatArt(Weapon::Staff, L"소림곤법", ShaolinMoves, Affinity::Heavy),
    PlannedArt(ArtKind::Attack, L"나한권", L"맨손으로 이어가는 근접 연타"),
    PlannedArt(ArtKind::Inner, L"역근경", L"내공 수련과 신체 강화"),
    PlannedArt(ArtKind::Movement, L"답석보", L"장애물을 넘어 거리를 좁히는 보법", true),
    PlannedArt(ArtKind::Defense, L"금강불괴", L"몸을 보호해 타격을 버티는 호신기"),
};
inline constexpr TrainingArt WudangArts[]{
    CombatArt(Weapon::Sword, L"태극검", TaijiMoves, Affinity::Feint),
    PlannedArt(ArtKind::Attack, L"신문십삼검", L"검끝을 좁은 틈으로 밀어 넣는 검법"),
    PlannedArt(ArtKind::Inner, L"태극호흡법", L"호흡을 통한 내공 회복", true),
    PlannedArt(ArtKind::Movement, L"제운종", L"높은 곳으로 오르거나 단차를 넘는 경공"),
    PlannedArt(ArtKind::Defense, L"태극권", L"공격을 흘리고 반격을 여는 권법의 방어 운용"),
};
inline constexpr TrainingArt HuashanArts[]{
    CombatArt(Weapon::Sword, L"화산검법", HuashanMoves, Affinity::Quick),
    CombatArt(Weapon::Sword, L"이십사수매화검법", PlumMoves, Affinity::Feint),
    PlannedArt(ArtKind::Inner, L"자하신공", L"내공 회복과 운용"),
    PlannedArt(ArtKind::Movement, L"매영보", L"빠른 방향 전환과 측면 이동", true),
    PlannedArt(ArtKind::Defense, L"매지봉검", L"검을 세워 정면을 방어", true),
};
inline constexpr TrainingArt QingchengArts[]{
    CombatArt(Weapon::Sword, L"송풍검법", QingchengMoves, Affinity::Quick),
    PlannedArt(ArtKind::Attack, L"최심장", L"맨손으로 빈틈을 노리는 근접 장법"),
    PlannedArt(ArtKind::Inner, L"청송운기법", L"전투 중 내공 회복", true),
    PlannedArt(ArtKind::Movement, L"세류표", L"짧게 옆으로 빠지는 경공"),
    PlannedArt(ArtKind::Defense, L"송근세", L"자세를 낮춰 정면 충격을 버티는 방어", true),
};
inline constexpr TrainingArt KunlunArts[]{
    CombatArt(Weapon::Sword, L"곤륜검법", KunlunMoves, Affinity::Feint),
    PlannedArt(ArtKind::Attack, L"설봉창법", L"창끝으로 좁은 길목을 견제", true),
    PlannedArt(ArtKind::Inner, L"설령운기법", L"내공 회복과 수련", true),
    PlannedArt(ArtKind::Movement, L"운룡대팔식", L"높낮이 전환과 연속 이동"),
    PlannedArt(ArtKind::Defense, L"설벽수세", L"방향을 유지하며 충격을 버티는 방어", true),
};
inline constexpr TrainingArt EmeiArts[]{
    CombatArt(Weapon::Sword, L"아미검법", EmeiMoves, Affinity::Feint),
    PlannedArt(ArtKind::Attack, L"아미창술", L"찌르기와 횡타를 섞은 창술"),
    PlannedArt(ArtKind::Inner, L"연등운기법", L"호흡을 가다듬어 내공을 회복", true),
    PlannedArt(ArtKind::Movement, L"연영보", L"가벼운 측면 이동과 거리 조절", true),
    PlannedArt(ArtKind::Defense, L"연화수검", L"검으로 들어오는 길을 비껴 막는 방어", true),
};
inline constexpr TrainingArt KongtongArts[]{
    PlannedArt(ArtKind::Attack, L"칠상권", L"한 번의 타격에 힘을 모으는 근접 권법"),
    PlannedArt(ArtKind::Attack, L"석문도법", L"도에 무게를 실어 넓게 베는 공격", true),
    PlannedArt(ArtKind::Inner, L"칠상조식법", L"강한 권격 뒤 호흡을 안정시키는 수련", true),
    PlannedArt(ArtKind::Movement, L"석령보", L"짧게 내딛어 접근하는 보법", true),
    PlannedArt(ArtKind::Defense, L"반석호체", L"충격을 흡수해 자세를 지키는 방어", true),
};
inline constexpr TrainingArt DiancangArts[]{
    CombatArt(Weapon::Sword, L"사일검법", DiancangMoves, Affinity::Quick),
    PlannedArt(ArtKind::Attack, L"회풍무류검", L"돌아 나오며 베는 검법"),
    PlannedArt(ArtKind::Inner, L"창산호흡법", L"연속 공격을 위한 내공 회복", true),
    PlannedArt(ArtKind::Movement, L"낙조보", L"전방으로 짧게 파고드는 보법", true),
    PlannedArt(ArtKind::Defense, L"회풍수검", L"회전하며 공격선을 벗어나는 방어", true),
};
inline constexpr TrainingArt ZhongnanArts[]{
    CombatArt(Weapon::Sword, L"천하삼십육검", ZhongnanMoves, Affinity::Heavy),
    PlannedArt(ArtKind::Attack, L"천하분파검", L"넓은 횡베기로 접근을 견제", true),
    PlannedArt(ArtKind::Inner, L"천하운기법", L"내공의 최대량을 늘리는 수련", true),
    PlannedArt(ArtKind::Movement, L"천하유보", L"공격과 공격 사이 거리 조절", true),
    PlannedArt(ArtKind::Defense, L"단류세", L"검으로 정면 공격을 받아내는 방어", true),
};
inline constexpr TrainingArt BeggarArts[]{
    CombatArt(Weapon::Staff, L"타구봉법", BeggarMoves, Affinity::Feint),
    CombatArt(Weapon::Staff, L"영사봉법", SpiritSnakeMoves, Affinity::Quick),
    PlannedArt(ArtKind::Inner, L"걸행호흡법", L"이동 사이 호흡을 가다듬어 내공 회복", true),
    PlannedArt(ArtKind::Movement, L"취보", L"불규칙한 발걸음으로 측면 이동", true),
    PlannedArt(ArtKind::Defense, L"봉횡수세", L"봉을 가로세워 전방을 지키는 방어", true),
};
inline constexpr TrainingArt NangongArts[]{
    CombatArt(Weapon::Sword, L"제왕검형", NangongMoves, Affinity::Heavy),
    PlannedArt(ArtKind::Attack, L"창궁무애검법", L"넓은 검로로 주변을 견제"),
    PlannedArt(ArtKind::Inner, L"창궁운기법", L"내공 최대량을 늘리는 가전 수련", true),
    PlannedArt(ArtKind::Movement, L"창공보", L"검거리를 열고 닫는 직선 보법", true),
    PlannedArt(ArtKind::Defense, L"창궁견수", L"전방을 방어하며 위치를 지키는 검세", true),
};
inline constexpr TrainingArt PengArts[]{
    CombatArt(Weapon::Saber, L"혼원벽력도", PengMoves, Affinity::Heavy),
    PlannedArt(ArtKind::Attack, L"벽뢰도법", L"도를 거두지 않고 이어 베는 도법", true),
    PlannedArt(ArtKind::Inner, L"혼원호흡법", L"강한 공격 사이 내공 회복", true),
    PlannedArt(ArtKind::Movement, L"진뢰보", L"짧은 전진으로 공격 거리를 좁히는 보법", true),
    PlannedArt(ArtKind::Defense, L"철척도세", L"두꺼운 도신으로 충격을 버티는 방어", true),
};
inline constexpr TrainingArt TangArts[]{
    PlannedArt(ArtKind::Attack, L"비도술", L"비도를 던져 단일 대상을 견제"),
    PlannedArt(ArtKind::Attack, L"만천화우", L"여러 암기를 넓게 펼쳐 접근을 견제"),
    PlannedArt(ArtKind::Inner, L"백독운기법", L"독기를 운용하는 내공 수련", true),
    PlannedArt(ArtKind::Movement, L"무영보", L"짧게 거리를 벌리는 보법", true),
    PlannedArt(ArtKind::Defense, L"만독불침", L"독 피해와 중독을 견디는 호신기"),
};
inline constexpr TrainingArt ZhugeArts[]{
    PlannedArt(ArtKind::Attack, L"칠성직검법", L"정면 길목을 겨냥하는 찌르기", true),
    PlannedArt(ArtKind::Formation, L"팔진도", L"아군과 통로를 지키는 진법"),
    PlannedArt(ArtKind::Inner, L"정심운기법", L"집중 상태에서 내공을 회복", true),
    PlannedArt(ArtKind::Movement, L"진보법", L"진형을 따라 빈자리를 메우는 보법"),
    PlannedArt(ArtKind::Defense, L"팔방수세", L"자리를 지키며 방어하는 자세", true),
};
inline constexpr TrainingArt MurongArts[]{
    PlannedArt(ArtKind::Attack, L"연환검법", L"이어서 베며 공격을 연결", true),
    PlannedArt(ArtKind::Inner, L"회성운기법", L"순환 호흡으로 내공 회복", true),
    PlannedArt(ArtKind::Movement, L"유성보", L"측면으로 돌며 위치를 바꾸는 보법", true),
    PlannedArt(ArtKind::Defense, L"두전성이", L"들어오는 힘을 돌려 반격을 여는 방어"),
    PlannedArt(ArtKind::Defense, L"회성호체", L"직격을 비껴 받아 피해를 줄이는 호신기", true),
};
inline constexpr TrainingArt HeavenlyDemonArts[]{
    PlannedArt(ArtKind::Attack, L"천마도법", L"넓은 도격으로 접근을 막는 공격", true),
    PlannedArt(ArtKind::Attack, L"마영검법", L"빠른 방향 전환으로 빈틈을 노리는 검법", true),
    PlannedArt(ArtKind::Inner, L"천마신공", L"내공 최대량을 늘리는 심법"),
    PlannedArt(ArtKind::Movement, L"천마군림보", L"짧고 묵직한 전진"),
    PlannedArt(ArtKind::Defense, L"흑천호체", L"내공으로 몸을 둘러 정면 충격을 버티는 방어", true),
};
inline constexpr TrainingArt HainanArts[]{
    CombatArt(Weapon::Sword, L"남해삼십육검", HainanMoves, Affinity::Heavy),
    PlannedArt(ArtKind::Attack, L"쇄파창법", L"긴 창으로 앞줄을 견제", true),
    PlannedArt(ArtKind::Inner, L"조석운기법", L"공격이 끊긴 틈에 내공 회복", true),
    PlannedArt(ArtKind::Movement, L"해조보", L"앞뒤 거리를 빠르게 바꾸는 보법", true),
    PlannedArt(ArtKind::Defense, L"암초세", L"자세를 고정해 전방 충격을 버티는 방어", true),
};
inline constexpr TrainingArt TianshanArts[]{
    PlannedArt(ArtKind::Attack, L"천산검법", L"절도 있는 직선 검격과 베기"),
    PlannedArt(ArtKind::Attack, L"빙설창법", L"긴 사거리로 접근을 끊는 창술", true),
    PlannedArt(ArtKind::Inner, L"한령운기법", L"내공 회복과 한랭 저항을 주제로 한 수련", true),
    PlannedArt(ArtKind::Movement, L"답설무흔", L"빠르게 지나가며 거리를 벌리는 경공"),
    PlannedArt(ArtKind::Defense, L"빙벽수세", L"좁은 공격선을 지키는 검세", true),
};
inline constexpr TrainingArt QuanzhenArts[]{
    CombatArt(Weapon::Sword, L"전진검법", QuanzhenMoves, Affinity::Quick),
    PlannedArt(ArtKind::Attack, L"중양검법", L"정면 검로를 이어 가는 검법"),
    PlannedArt(ArtKind::Inner, L"선천공", L"기초 내공과 회복을 다지는 심법"),
    PlannedArt(ArtKind::Movement, L"청허보", L"흐트러진 자세에서 거리를 재정비", true),
    PlannedArt(ArtKind::Defense, L"현문수검", L"정면 방어를 오래 유지하는 검세", true),
};
inline constexpr TrainingArt GumuArts[]{
    CombatArt(Weapon::Sword, L"옥녀소심검", GumuMoves, Affinity::Feint),
    PlannedArt(ArtKind::Attack, L"천라지망식", L"빠른 손놀림으로 근접 빈틈을 봉쇄"),
    PlannedArt(ArtKind::Inner, L"옥녀심경", L"가벼운 동작을 위한 호흡과 내공 수련"),
    PlannedArt(ArtKind::Movement, L"옥영보", L"공격 직후 짧게 물러나는 보법", true),
    PlannedArt(ArtKind::Defense, L"설의피격", L"정면을 피해서 충격을 흘리는 방어", true),
};
inline constexpr TrainingArt SongshanArts[]{
    PlannedArt(ArtKind::Attack, L"숭산검법", L"강한 횡베기로 전방을 제압"),
    PlannedArt(ArtKind::Attack, L"철령장", L"손바닥으로 근거리 적을 밀어내는 장법", true),
    PlannedArt(ArtKind::Inner, L"숭령운기법", L"내공 최대량을 늘리는 수련", true),
    PlannedArt(ArtKind::Movement, L"등악보", L"경사와 단차를 오르는 보법", true),
    PlannedArt(ArtKind::Defense, L"철령검벽", L"검을 세워 정면을 지키는 방어", true),
};
inline constexpr TrainingArt TaishanArts[]{
    PlannedArt(ArtKind::Attack, L"태산십팔반", L"공격선을 꺾으며 베고 찌르는 검법"),
    PlannedArt(ArtKind::Attack, L"반룡창법", L"창을 회전시켜 길목을 지키는 공격", true),
    PlannedArt(ArtKind::Inner, L"태악호흡법", L"내공 회복과 자세 안정", true),
    PlannedArt(ArtKind::Movement, L"산등보", L"오르막과 내리막에서 자세를 잡는 보법", true),
    PlannedArt(ArtKind::Defense, L"태악부동세", L"발을 고정하고 충격을 견디는 방어", true),
};
inline constexpr TrainingArt HengshanArts[]{
    PlannedArt(ArtKind::Attack, L"회풍낙안검", L"회전과 측면 베기를 섞는 검법"),
    PlannedArt(ArtKind::Attack, L"낙안연검", L"짧은 검격을 여러 번 이어가는 공격", true),
    PlannedArt(ArtKind::Inner, L"회풍운기법", L"공격 사이 호흡을 되돌려 내공 회복", true),
    PlannedArt(ArtKind::Movement, L"안영보", L"가파른 방향 전환을 돕는 보법", true),
    PlannedArt(ArtKind::Defense, L"회풍완검", L"들어오는 무기를 바깥으로 흘리는 방어", true),
};
inline constexpr TrainingArt NorthernHengshanArts[]{
    PlannedArt(ArtKind::Attack, L"만화검법", L"촘촘하고 짧은 검격으로 빈틈을 막는 검법"),
    PlannedArt(ArtKind::Attack, L"산화지검", L"여러 방향의 빈틈을 찌르는 검법", true),
    PlannedArt(ArtKind::Inner, L"정화운기법", L"안정적으로 내공을 회복", true),
    PlannedArt(ArtKind::Movement, L"화영보", L"측면으로 빠지며 거리를 확보", true),
    PlannedArt(ArtKind::Defense, L"화막수검", L"검을 돌려 근접 공격을 걷어내는 방어", true),
};
inline constexpr TrainingArt YangArts[]{
    CombatArt(Weapon::Spear, L"양가창법", YangMoves, Affinity::Quick),
    PlannedArt(ArtKind::Attack, L"오랑팔괘곤", L"봉을 회전시켜 다수를 밀어내는 공격"),
    PlannedArt(ArtKind::Inner, L"군진호흡법", L"전투를 이어가기 위한 호흡과 내공 수련", true),
    PlannedArt(ArtKind::Movement, L"교진보", L"전열과 후열을 빠르게 오가는 보법", true),
    PlannedArt(ArtKind::Defense, L"철창수진", L"창을 가로세워 길목을 방어", true),
};
inline constexpr TrainingArt YueArts[]{
    CombatArt(Weapon::Spear, L"악가창법", YueMoves, Affinity::Quick),
    PlannedArt(ArtKind::Attack, L"악가권", L"가까이 붙은 적을 밀어내는 권법"),
    PlannedArt(ArtKind::Inner, L"장군운기법", L"오래 싸우기 위한 내공 수련", true),
    PlannedArt(ArtKind::Movement, L"진문보", L"전방을 향해 빠르게 거리를 좁히는 보법", true),
    PlannedArt(ArtKind::Defense, L"수문창세", L"창으로 정면 진입을 버티는 방어", true),
};
inline constexpr TrainingArt SnowMountainArts[]{
    PlannedArt(ArtKind::Attack, L"설산검법", L"날렵하게 찌르고 짧게 물러나는 검법", true),
    PlannedArt(ArtKind::Attack, L"설봉도법", L"넓은 횡베기로 길목을 지키는 도법", true),
    PlannedArt(ArtKind::Inner, L"설령호흡법", L"장거리 이동을 위한 내공 수련", true),
    PlannedArt(ArtKind::Movement, L"설척보", L"눈 덮인 지형을 빠르게 지나는 보법", true),
    PlannedArt(ArtKind::Defense, L"설문수세", L"한 방향을 지키며 충격을 흡수하는 방어", true),
};
inline constexpr TrainingArt MaoshanArts[]{
    PlannedArt(ArtKind::Attack, L"모산법검", L"검에 부적을 결합한 공격", true),
    PlannedArt(ArtKind::Formation, L"봉문부진", L"부적으로 길목을 지키는 진법", true),
    PlannedArt(ArtKind::Inner, L"청정운기법", L"집중 유지와 내공 회복", true),
    PlannedArt(ArtKind::Movement, L"답부보", L"부적을 둔 지점으로 빠르게 움직이는 보법", true),
    PlannedArt(ArtKind::Defense, L"호신부", L"부적으로 한 차례 충격을 막는 방어", true),
};
