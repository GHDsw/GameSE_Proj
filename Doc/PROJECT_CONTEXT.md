# 프로젝트 컨텍스트: OpenGL 2.5D 사이버펑크 무한 오픈월드

브랜치 운영과 검증 담당은 [DEVELOPMENT_WORKFLOW.md](DEVELOPMENT_WORKFLOW.md)를 따른다.
현재 진행 상태와 남은 작업은 해당 Phase의 `PHASE<n>_STATUS.md`를 먼저 확인한다.

> 이 문서는 Codex가 구현 계획 수립, 아키텍처 결정, 코드 작성, 테스트 작성에 직접 사용할 기준 문서다. 여기에서 **확정 사항**으로 표시한 요구는 임의로 변경하지 않는다. 수치와 자료형 예시는 초기 기본값이며, 프로파일링이나 테스트 결과에 따라 설정값으로 조정할 수 있다.

## 프로젝트 목표

OpenGL 기반의 **2.5D 고정 쿼터뷰 시점**으로, 현실적인 대륙 규모의 무한 오픈월드를 절차적으로 생성한다. 세계관은 사이버펑크이며, 미국형 대도시 구조를 참고한 여러 도시와 도시 사이의 광대한 황무지, 노마드 캠프, 무법자 활동 지역이 끊김 없이 이어져야 한다.

최우선 목표는 도시의 전체적인 입체감이나 스카이라인을 과시하는 것이 아니라, 플레이어가 **“이 도시에서 실제로 살아가고 있다”**고 느끼게 하는 것이다. 이를 위해 도시는 장식용 건물 집합이 아니라 주거, 일자리, 상업, 교통, 치안, 시간대, 지역 사회가 서로 연결된 생활 공간이어야 한다.

핵심 경험은 다음과 같다.

- 한 도시의 주거지, 상점, 직장, 산업지대, 유흥가, 교통 허브를 일상적으로 오간다.
- 시간대에 따라 통근 인구, 차량 흐름, 영업 중인 상점, 거리의 위험도와 분위기가 달라진다.
- 부유한 기업 지구, 쇠퇴한 산업 지구, 빈민가, 교외가 서로 다른 생활 리듬과 주민 구성을 가진다.
- 도시를 벗어나면 교외에서 황무지로 자연스럽게 전환되고, 폐기된 기반 시설과 소규모 정착지, 노마드 캠프, 무법자 활동을 만난다.
- 장거리를 이동하면 다시 성격과 사회 구조가 다른 도시가 나타난다.
- 같은 월드 시드와 생성기 버전에서는 언제나 같은 세계가 재현된다.

첫 프로토타입의 성공 기준은 고품질 그래픽이 아니다. 단순한 색과 도형만으로도 카메라를 이동했을 때 **도시 → 교외 → 황무지 → 작은 정착지 → 다른 도시**가 설득력 있게 이어지고, 각 장소가 그 위치에 존재하는 이유를 데이터로 설명할 수 있어야 한다.

---

## 확정 사항

### 표현과 카메라

- 렌더링 API는 **OpenGL**이다.
- 그래픽 형식은 **2.5D**다. 월드와 게임플레이는 주로 2D 평면 좌표를 사용하되, 건물 높이, 고가도로, 그림자, 레이어와 깊이 정렬 등은 제한적인 3D 표현을 사용할 수 있다.
- 시점은 **고정 쿼터뷰**다. 평면 월드 좌표를 대각선 방향에서 비스듬히 내려다보는 화면 좌표로 투영한다.
- **카메라 회전은 구현하지 않는다.** 모든 아트, 가시성, 컬링, 입력, 좌표 변환은 고정된 카메라 방향을 전제로 한다. WASD는 화면상의 상·하·좌·우 이동에 대응한다.
- 건물 내부는 전부 생성하지 않는다. 외관 전용 건물과 진입 가능한 건물을 구분하고, 필요한 내부만 별도 시드로 생성한다.

### 세계와 분위기

- 세계관은 **사이버펑크**다.
- 월드는 현실적인 대륙형 지형을 갖는 사실상 무한한 오픈월드다.
- 도시 형태는 미국형 대도시 구조를 참고한다. 다운타운, 기업 중심지, 산업지대, 물류지대, 고밀도·저밀도 주거지, 교외, 대형 간선도로와 고속도로, 큰 산업 블록 등 기능적 차이를 반영한다.
- 도시 밖에는 황무지, 폐기된 기반 시설, 노마드 캠프와 정착지, 기업 통제 지역, 무법자 활동 지역이 존재한다.
- 모든 장소는 무작위 장식이 아니라 지형, 자원, 교통, 치안, 경제, 세력 영향력으로 그 존재 이유를 설명할 수 있어야 한다.

### 생성과 저장

- 생성은 **시드 기반 결정적 절차 생성**이어야 한다.
- 결과를 결정하는 기본 키는 `WorldSeed + 좌표 + 시스템 범주 + 생성기 버전`이다.
- 월드 공간 계층은 **Macro Region → Region → Sector → Chunk**다.
- 상위 계층이 도시, 주요 도로, 지구 등 큰 결정을 내리고, Chunk는 이를 실제 렌더·충돌 오브젝트로 구체화한다.
- 기본 월드는 시드로 재생성하며, 저장 파일에는 플레이로 인해 **변경된 사항만** 기록한다.
- 월드 생성과 런타임 생활 시뮬레이션은 반드시 분리한다.

---

## 시스템 아키텍처

### 전체 파이프라인

```text
World Seed / Generator Version
    ↓
Macro Region Generator
    ↓
Terrain / Climate / Moisture / Resource / Hazard Fields
    ↓
Settlement Candidate Generator
    ↓
City Placement / Settlement Grade / CityProfile
    ↓
Intercity Transport Network Generator
    ↓
Region Generator
    ↓
City Generator 또는 Wasteland Generator
    ↓
Sector Generator
    ↓
Chunk Materializer
    ↓
OpenGL Renderer + Runtime Population / Traffic / Commerce / Encounter Simulation
    ↓
Delta Persistence
```

`Chunk Materializer`는 새로운 도시나 주요 도로를 자의적으로 결정하지 않는다. 상위 계층이 이미 결정한 논리 데이터를 읽고 지형 메시, 도로 메시, 건물 인스턴스, 소품, 충돌체와 내비게이션 데이터를 만든다.

### 권장 모듈 경계

```text
core/
  coordinates       정수 월드 좌표, 계층 좌표 변환, floating origin
  seed              파생 시드, 해시, 결정적 PRNG, 생성기 버전
  math              노이즈, 그래프, 폴리곤, 공간 질의

generation/
  macro_region      대륙 지형, 기후, 자원, 위험도
  settlement        도시 후보, 도시 등급, CityProfile
  transport         도시 간 도로·철도 그래프와 실제 경로
  city              경계, 중심지, 도로, 지구, 블록, 필지, 건물
  wasteland         폐시설, 자원점, 정착지, 세력권, 조우 구역
  chunk             상위 데이터를 런타임 자산으로 구체화

simulation/
  population        Persistent / Simulated / Ambient NPC
  traffic           상세 차량과 원거리 교통 통계
  commerce          영업시간, 수요, 공급, 방문 목적지
  schedule          시간대별 주민·노동자·방문자 흐름
  factions          기업, 노마드, 무법자, 지역 사회 상태
  encounters        상태 기반 사건 선택과 구체화

runtime/
  streaming         Chunk LOD, 로드·활성·언로드 수명주기
  origin            floating origin 이동
  renderer          OpenGL 2.5D 렌더링
  persistence       월드 메타데이터와 ChunkDelta
```

### 좌표와 공간 계층

초기 기준값은 다음과 같다.

```text
1 World Unit = 1 meter
Chunk        =   128m ×   128m
Sector       = 1,024m × 1,024m = 8 × 8 Chunks
Region       = 8,192m × 8,192m = 8 × 8 Sectors
Macro Region = 65,536m × 65,536m = 8 × 8 Regions
```

- 영속 월드 위치는 `int64` 정수 좌표로 관리한다.
- 음수 좌표에서도 동일하게 동작하는 floor division을 별도 유틸리티로 구현한다.
- 렌더링과 물리에는 플레이어 주변의 로컬 `float` 좌표만 전달한다.
- 플레이어가 임계 거리를 이동하면 floating origin을 재배치한다.
- 계층 크기는 하드코딩하지 말고 하나의 설정 또는 상수 모듈에서 관리한다.

### 시드와 결정성 계약

시스템별 파생 시드를 사용하여 한 시스템의 코드 변경이 다른 시스템 결과를 불필요하게 바꾸지 않게 한다.

```text
WorldSeed
 ├─ TerrainSeed
 ├─ ClimateSeed
 ├─ ResourceSeed
 ├─ SettlementSeed
 ├─ RoadSeed
 ├─ DistrictSeed
 ├─ BuildingSeed
 ├─ InteriorSeed
 └─ EncounterSeed
```

권장 형태:

```cpp
uint64_t DeriveSeed(
    uint64_t worldSeed,
    int64_t x,
    int64_t y,
    uint64_t category,
    uint32_t generatorVersion);
```

- 생성 코드에서는 전역 RNG, 시스템 시간, 컨테이너의 비결정적 순회 순서를 사용하지 않는다.
- 동일 입력에 대한 해시와 PRNG 알고리즘을 명시적으로 고정한다.
- 생성 단계마다 안정적인 ID를 만든다. 배열 인덱스나 메모리 주소를 ID로 사용하지 않는다.
- 생성 결과 스냅샷 또는 해시를 테스트해 리팩터링 중 의도하지 않은 변화가 드러나게 한다.
- 생성 알고리즘을 의도적으로 바꿀 때는 `generatorVersion`과 저장 호환 정책을 함께 갱신한다.

### 생성과 런타임의 경계

| 생성 시스템이 결정 | 런타임 시뮬레이션이 결정 |
|---|---|
| 도시와 정착지의 위치 | 현재 활성 NPC와 차량의 구체적 위치 |
| 도시 등급과 CityProfile | NPC의 오늘 일정과 목적지 |
| 도로·철도와 건물의 기본 배치 | 현재 교통량과 정체 |
| 건물 용도, 수용 인원, 영업시간 | 실제 입주자, 근무자, 방문자 |
| 지역 인구·경제·치안 기준치 | 현재 영업 상태와 거리 활동 |
| 세력 영향력과 조우 확률장 | 이번에 구체화할 사건과 참여자 |

멀리 있는 지역은 통계 상태만 갱신한다. 플레이어가 접근할 때 통계를 구체적인 NPC, 차량, 사건으로 materialize하고, 멀어지면 중요한 변화만 남기고 다시 집계 상태로 축약한다.

---

## 데이터 구조

아래 구조는 언어 독립적인 논리 모델이다. 실제 코드에서는 대규모 중첩 배열 대신 좌표 키 기반 생성, 캐시와 핸들을 사용한다.

```cpp
using WorldCoord = int64_t;
using StableID   = uint64_t;

struct WorldPosition { WorldCoord x, y; };
struct ChunkCoord { int64_t x, y; };
struct SectorCoord { int64_t x, y; };
struct RegionCoord { int64_t x, y; };
struct MacroRegionCoord { int64_t x, y; };

struct WorldMetadata {
    uint64_t worldSeed;
    uint32_t generatorVersion;
    uint32_t saveSchemaVersion;
};
```

### Macro Region과 환경 필드

```cpp
enum class BiomeType {
    Desert, DryPlain, Grassland, Forest, Mountain, Wetland, Coastal
};

enum class EnvironmentType {
    Natural,
    IndustrialPolluted,
    NuclearWasteland,
    AbandonedAgriculture,
    MegaLandfill,
    CorporateTerritory
};

struct MacroRegionData {
    MacroRegionCoord coord;
    HeightField height;
    ClimateField climate;
    MoistureField moisture;
    ResourceField resources;
    HazardField hazards;
    vector<CityAnchor> cities;
    vector<TransportLink> highways;
    vector<TransportLink> railways;
};
```

실제 환경 유형은 `BiomeType + EnvironmentType`의 조합이다. 예: `DryPlain + IndustrialPolluted`, `Desert + NuclearWasteland`, `Forest + CorporateTerritory`.

### 도시와 정착지

```cpp
enum class SettlementType {
    Outpost, Village, Town, City, MajorCity, MegaCity
};

struct CityAnchor {
    StableID id;
    WorldPosition position;
    SettlementType type;
    float influenceRadius;
};

struct CityProfile {
    float density;
    float wealth;
    float corporateControl;
    float crime;
    float pollution;
    float industrialization;
    float verticality;
    float roadRegularity;
    IndustryType primaryIndustry;
};
```

`CityProfile`은 단일 도시 enum보다 우선한다. 예를 들어 높은 부·기업 통제·도로 규칙성은 기업형 메가시티를, 낮은 부와 높은 범죄·오염·산업화는 쇠퇴한 산업도시를 만든다.

### 도시 내부 구조

```cpp
enum class UrbanCenterType {
    Downtown, CommercialCenter, IndustrialCenter,
    CorporateCenter, TransitHub, OldTown
};

enum class DistrictType {
    Downtown, Commercial, ResidentialHigh, ResidentialLow,
    Industrial, Corporate, Slum, Entertainment, Logistics, Government
};

enum class UrbanRoadClass { Arterial, Collector, Local, Alley };

struct RoadNode { StableID id; WorldPosition position; };

struct RoadEdge {
    StableID id;
    StableID a, b;
    UrbanRoadClass roadClass;
    int lanes;
    float speedLimit;
    float capacity;
};

struct CityBlock {
    StableID id;
    Polygon polygon;
    DistrictType district;
};

struct Lot {
    StableID id;
    Polygon polygon;
    StableID frontageRoad;
};

struct BuildingData {
    StableID id;
    BuildingUse use;
    Polygon footprint;
    int floors;
    int residents;
    int workers;
    Time openTime;
    Time closeTime;
    bool enterable;
    vector<Entrance> entrances;
};
```

진입 가능한 건물의 내부 시드는 `Hash(WorldSeed, BuildingID, InteriorCategory, GeneratorVersion)`으로 만든다.

### 도시 간 교통망

```cpp
enum class RoadClass {
    DirtRoad, LocalRoad, Highway, Interstate, CorporateExpressway
};

struct TransportLink {
    StableID id;
    StableID settlementA, settlementB;
    RoadClass roadClass;
    bool hasFreightRail;
    Polyline route;
};
```

### 인구와 저장 데이터

```cpp
enum class NPCSimulationTier { Persistent, Simulated, Ambient };

struct ChunkDelta {
    ChunkCoord coord;
    vector<DestroyedObject> destroyed;
    vector<PlacedObject> placed;
    vector<ModifiedBuilding> modified;
    vector<PersistentNPCState> persistentNPCs;
    vector<ConsumedUniqueLoot> consumedLoot;
};
```

저장 파일은 최소한 `WorldMetadata`, 플레이어 상태, 퀘스트·세력 등 전역 변화, 좌표별 `ChunkDelta`를 포함한다.

---

## 생성 규칙

### 1. 대륙 지형, 기후와 자원

높이는 단일 Perlin 노이즈가 아니라 서로 다른 규모의 필드를 합성한다.

```text
Height = ContinentalNoise + RidgeMountainNoise + LocalReliefNoise
```

- `ContinentalNoise`: 대륙, 해안선, 광역 분지와 고원.
- `RidgeMountainNoise`: 방향성을 가진 산맥과 능선.
- `LocalReliefNoise`: 지역 언덕과 작은 지형 변화.
- 기후와 습도는 위도에 해당하는 광역 변화, 고도, 해양·수계 거리, 우세풍 등과 결합한다.
- 자원과 위험도는 지질·지형과 인간 활동 이력에 연동한다.
- 바이옴과 인간 환경을 따로 계산한 뒤 조합해 자연 지형과 사이버펑크 산업 흔적을 함께 표현한다.

### 2. 도시 입지

도시를 균일 랜덤으로 배치하지 않는다. 후보 적합도는 다음 개념을 포함한다.

```text
CityScore =
    Flatness
  + WaterAccess
  + ResourceAccess
  + TransportPotential
  - MountainPenalty
  - HazardPenalty
```

- 모든 항은 정규화하고 데이터로 가중치를 조정할 수 있게 한다.
- 높은 점수의 후보를 선택하되 Poisson disk sampling 또는 동등한 최소 거리 제약으로 도시가 과밀하게 붙는 것을 막는다.
- Macro Region 경계의 후보를 생성할 때 인접 Macro Region도 함께 조회해 경계 불연속과 중복 도시를 방지한다.

### 3. 도시 등급과 CityProfile

도시 등급은 다음 요인을 조합한다.

```text
PopulationPotential
 ResourceValue
 TransportCentrality
 CorporateInvestment
 HistoricalGrowth
```

- 먼저 후보 도시망의 최소 연결을 계산하고 `TransportCentrality`를 반복 평가할 수 있다.
- 등급은 `Outpost → Village → Town → City → MajorCity → MegaCity`다.
- 등급은 규모와 중심지 수의 범위를 정하고, `CityProfile`은 실제 성격과 형태를 정한다.
- 인접 도시와 똑같은 프로필이 반복되지 않도록 지역 경제 관계와 경쟁·의존성을 반영한다.

### 4. 도시 간 교통망

- 도시와 정착지를 노드로 하는 그래프를 만든다.
- Minimum Spanning Tree로 모든 주요 정착지의 최소 연결성을 확보한다.
- 교역량, 인구, 자원 보완 관계, 기업 투자, 우회성 필요를 기준으로 추가 간선을 만든다.
- 연결 등급 예시는 다음과 같다.
  - MegaCity ↔ MegaCity: Interstate 또는 CorporateExpressway.
  - 산업도시 ↔ 광산도시: Highway 및 FreightRail 후보.
  - Village ↔ 간선망: LocalRoad.
- 실제 경로는 직선이 아니라 비용 맵에서 A* 또는 계층형 경로 탐색으로 구한다.

```text
TerrainCost = Distance + SlopePenalty + WaterPenalty + MountainPenalty
```

도로 등급에 따라 비용을 다르게 한다. 기업 고속도로는 교량과 터널 비용이 낮아 비교적 직선적일 수 있고, 낡은 지방도로는 지형을 따라 굽는다.

### 5. 도시 내부 생성 순서

다음 순서를 반드시 지킨다.

```text
City Boundary
    ↓
Urban Centers
    ↓
Major Roads
    ↓
Districts
    ↓
Secondary Roads
    ↓
Blocks
    ↓
Lots
    ↓
Buildings
```

즉 **도시 기능 → 이동 수요 → 도로 → 건물** 순서다. 건물을 먼저 흩뿌린 뒤 도로를 억지로 연결하지 않는다.

#### 경계

원형 경계를 금지한다. 중심부에서 아래 성장 점수로 셀이나 폴리곤을 확장해 도시가 지형과 교통축을 따라 성장한 흔적을 만든다.

```text
GrowthScore =
    FlatTerrain
  + HighwayAccess
  + ExistingUrbanArea
  - RiverBarrier
  - MountainBarrier
  - PollutionPenalty
```

#### 중심지

- 큰 도시는 단일 도심이 아니라 Downtown, Corporate Center, Industrial Center, Transit Hub, Old Town, 교외 상업 중심지 등 여러 중심을 갖는다.
- 각 중심지는 일자리, 방문 수요, 밀도, 토지가, 도로 수요에 영향을 준다.
- 도시 등급과 CityProfile에 따라 중심지 수, 종류, 거리, 상대적 영향력이 달라진다.

#### 주요 도로와 2차 도로

- 주요 도로는 중심지, 고속도로 진입부, 산업·물류 시설을 연결한다.
- 도로 계층은 `Arterial → Collector → Local → Alley`다.
- 미국형 도시의 큰 간선도로, 격자형 구획, 교외의 굽은 도로, 대형 산업 접근로를 District와 CityProfile에 맞게 혼합한다.
- 도로 그래프는 렌더링 모양뿐 아니라 차량 경로, 통행 용량, 소음, 상업 접근성의 기반이다.

#### 지구

- 중심지의 영향력 확산 또는 가중 Voronoi를 초기 분할로 사용할 수 있다.
- 결과를 그대로 쓰지 말고 도로, 강, 철도, 지형, 오염 경계로 보정한다.
- 지구마다 밀도, 부, 범죄, 용도 혼합, 보행량, 차량량, 건물 원형 집합을 다르게 설정한다.

#### 블록과 필지

- 도로 사이의 폐합 폴리곤을 블록으로 만든다.
- Downtown은 작은 블록, Suburb는 큰 블록, Industrial은 매우 큰 블록이 기본 경향이다.
- 블록은 지역 성격에 맞는 규칙성과 불규칙성을 가진다.
- 필지는 도로 접면(frontage)을 먼저 확보하도록 분할한다. 도로 접근이 없는 일반 필지를 무분별하게 만들지 않는다.

#### 건물

- 필지 크기, 지구, 부, 밀도, 산업, 도로 접근, 주변 수요로 용도를 선택한다.
- 예: `Corporate + High Wealth → OfficeTower`, `Residential + Low Wealth → Apartment/Tenement`, `Industrial → Warehouse/Factory`.
- 모든 건물은 최소한 용도, 주민 수용량, 노동자 수용량, 영업시간, 출입구를 갖는다.
- 건물 높이는 2.5D 가독성을 해치지 않는 범위에서 `verticality`와 중심지 영향으로 정한다.
- 내부는 외관 전용과 진입 가능으로 구분한다. 진입 가능 내부는 필요 시 BuildingID 기반으로 생성한다.

### 6. 황무지

도시 밖은 `WastelandGenerator`가 다음 순서로 처리한다.

```text
Terrain
    ↓
Abandoned Infrastructure
    ↓
Resource Points
    ↓
Small Settlements
    ↓
Faction Territory
    ↓
Encounter Zones
```

- 황무지의 핵심 구조는 도시 간 도로, 철도, 송전선, 폐산업 시설 같은 기반망이다.
- 폐시설은 과거의 교통과 산업 논리를 따라 배치한다. 아무 이유 없이 사막 한가운데 반복 배치하지 않는다.
- 도시에서 멀어질수록 항상 콘텐츠 밀도가 단조롭게 감소하지는 않는다. 자원점·물류축·국경·세력권 때문에 국지적 밀집이 생길 수 있다.

### 7. 노마드 캠프와 정착지

노마드 캠프는 다음 적합도에 따라 생성한다.

```text
NomadScore =
    RoadProximity
  + SalvageResource
  + WaterAccess
  + HiddenTerrain
  - CorporateControl
```

- 캠프는 이동과 생존이 가능한 곳이어야 한다.
- 캠프 규모와 지속성은 자원, 물, 교역량, 위협, 세력 관계로 결정한다.
- 도로 바로 위가 아니라 접근은 가능하면서 감시와 공격을 피할 수 있는 지형을 선호한다.
- 캠프와 도시·다른 캠프 사이에 교역, 적대, 의존 관계를 기록해 지역 사회 차이를 만든다.

### 8. 무법자와 조우 구역

무법자는 단순 랜덤 스폰이 아니라 지역 상태의 결과다.

```text
BanditActivity =
    LowSecurity
  + HighTraffic
  + HighCargoValue
  + DistanceFromCity
```

- 물류량과 화물 가치가 높은데 치안이 낮은 도로에서는 매복, 약탈, 호송대 습격 가능성이 높다.
- 가치가 없고 통행도 없는 깊은 황무지는 오히려 텅 비어 있을 수 있다.
- 세력권, 최근 사건, 플레이어 행동으로 활동도가 변할 수 있으며 이 변화는 통계 또는 Delta로 저장한다.
- 생성기는 조우 가능성과 유형을 정하고, 런타임은 현재 상황에 맞춰 실제 참여자와 위치를 구체화한다.

---

## 런타임 규칙

### 도시 생활 우선 원칙

NPC 수를 무조건 늘리는 대신 건물 기능과 이동 이유를 연결한다.

```text
아파트 → 주민의 출발·귀가 지점
공장·사무실 → 노동자의 출근 목적지
상점·시장 → 고객과 물류의 목적지
학교·병원·행정시설 → 시간대별 공공 수요
유흥가 → 야간 인구와 치안 변화
```

같은 도시 안에서도 지구별로 소득, 직업, 언어·문화적 분위기, 기업 의존도, 범죄, 경찰 대응, 보행과 차량 비율, 영업시간이 달라야 한다. 도시마다 주력 산업과 교통 관계가 다르므로 생활 리듬도 달라야 한다.

### NPC 계층

- **Persistent NPC**: 스토리 NPC, 동료, 관계를 맺은 인물. 신원, 관계, 인벤토리, 상태를 완전 저장한다.
- **Simulated NPC**: 현재 플레이어가 있는 Region 또는 인접 활성 범위의 주민. 집, 직장, 일정, 목적지를 가진 경량 상태로 시뮬레이션한다.
- **Ambient NPC**: 통계에 맞춰 주변에 나타나는 행인. 중요한 상호작용이 없으면 언로드 시 개별 저장하지 않는다.
- Ambient NPC가 플레이어와 의미 있는 관계를 맺거나 고유 사건의 당사자가 되면 Persistent로 승격할 수 있다.

### 교통

- 차량은 `RoadGraph`를 따라 이동하며 차선 수, 속도 제한, 용량, 도로 등급을 사용한다.
- 상세 활성 범위에서는 개별 차량을 시뮬레이션한다.
- 원거리에서는 `TrafficDensity`, 구간별 유량, 지연, 사고·차단 상태 같은 집계만 유지한다.
- 플레이어 접근 시 집계값에 맞춰 차량을 생성하고, 이탈 시 중요한 차량과 사건만 남긴다.
- 출퇴근, 영업시간, 산업 교대, 행사, 범죄와 도로 차단이 교통량에 영향을 준다.

### 상업과 시간대

- 건물의 영업시간과 인력, 공급 상태가 실제 개점 상태를 정한다.
- 시간대는 단순 조명 변경이 아니라 인구 흐름, 차량량, 상업 수요, 치안과 조우 유형을 바꾼다.
- 상점 재고와 가격은 도시 프로필, 지역 부, 공급망, 최근 교통 장애를 반영할 수 있다.
- 멀리 있는 지역은 개별 거래 대신 집계 경제 모델로 갱신한다.

### Chunk 스트리밍

최소 세 가지 상태를 둔다.

```text
Active:   완전 렌더, 충돌, 상세 NPC·차량·상호작용
Loaded:   저해상도 표현과 집계 상태, 상세 시뮬레이션 없음
Unloaded: 메모리에서 제거, 시드와 Delta로 복원 가능
```

- 현재 Chunk 주변은 Active, 그 바깥 고리는 Loaded, 더 먼 곳은 Unloaded로 둔다.
- 이동 방향과 속도를 이용해 선행 로드한다.
- 로드 순서는 지형 → 주요 도로 → 건물 → 소품 → 런타임 개체다.
- 언로드 순서는 런타임 개체 축약·Delta 기록 → GPU/물리 자원 반환 → 논리 캐시 정리다.
- Chunk 경계를 가로지르는 도로, 강, 블록은 상위 계층 데이터와 안정적 ID로 양쪽 결과가 정확히 맞아야 한다.
- 생성 작업은 백그라운드에서 가능하지만 OpenGL 자원 생성·파괴는 유효한 렌더 컨텍스트가 있는 스레드에서 수행한다.

### Persistence

- 저장하지 않은 기본 상태는 항상 시드로 다시 만든다.
- 파괴된 오브젝트, 배치한 오브젝트, 변경된 건물, 획득한 고유 아이템, Persistent NPC 상태, 퀘스트·세력·지역 통계 변화만 저장한다.
- Delta 적용 순서는 `기본 생성 → 전역 변화 → ChunkDelta → 현재 런타임 구체화`다.
- 저장에는 월드 시드, 생성기 버전, 저장 스키마 버전을 기록한다.
- 원자적 저장 또는 임시 파일 교체 방식으로 손상을 방지하고, 스키마 마이그레이션 테스트를 둔다.

---

## 구현 순서

각 Phase는 실행 가능한 데모와 자동 검증을 남긴 뒤 다음 단계로 간다.

### Phase 1 — 좌표와 Seed

- `int64` 월드 좌표, 계층 좌표와 음수 floor division 구현.
- 결정적 PRNG, 범주별 파생 시드, 안정적 ID와 생성기 버전 구현.
- floating origin의 좌표 변환 골격 구현.
- 동일 입력 반복, 생성 순서 변경, 경계·음수 좌표에 대한 결정성 테스트 작성.

**완료 기준:** 같은 시드와 좌표가 실행 순서와 관계없이 같은 결과·ID를 만들며, 큰 좌표에서도 로컬 변환이 안정적이다.

### Phase 2 — World Terrain

- Macro Region/Region 데이터와 경계 샘플링 구현.
- 대륙, 산맥, 지역 굴곡, 수계 기초, 기후, 습도, 바이옴, 인간 환경 필드 구현.
- 인접 Macro Region 경계의 연속성 시각화와 테스트 작성.

**완료 기준:** 여러 Macro Region을 이동해도 이음새 없는 대륙형 지형과 설명 가능한 환경 분포가 나온다.

### Phase 3 — 도시 위치

- CityScore 필드, 후보 샘플링, 최소 거리 제약 구현.
- 도시 등급과 초기 CityProfile 생성.
- 도시 입지 근거와 점수를 디버그 오버레이로 표시.

**완료 기준:** 도시는 지형·물·자원·교통 잠재력과 연결된 위치에 있으며 경계 중복이 없다.

### Phase 4 — 도시 간 교통망

- 도시 그래프, MST, 추가 경제 간선 구현.
- 도로 등급과 화물 철도 여부 결정.
- 비용 맵 기반 실제 경로와 Chunk 경계 통과 데이터 구현.

**완료 기준:** 모든 주요 도시가 연결되고 도로가 등급별로 지형을 다르게 따르며 고립·중복·끊김을 자동 검출한다.

**Phase 4 구현 계약(v15):** 도시 입지를 바꾸지 않고, 도시와 별도의
도로 접속점·해상 경유점으로 연결된 전역 간선망을 둔다. 각 지역의
도시 MST 대표가 이 망에 접속하며 빈 지역에서도 간선을 조회한다.
접속점은 도시·인구·건물로 세지 않는다. 월드 진입점은
`TransportGenerator::TryGenerateMacroRegion`이며, 지역 계획 검사만 하는
`TryGenerateRegionalPlan`과 구분한다. 링크 끝점은 도시 또는 접속점이다.
전체 연결의 근거와 자동 검증은 `PHASE4_STATUS.md`에 기록한다.

### Phase 5 — 도시 하나

- 하나의 대표 도시를 대상으로 경계 → 중심지 → 주요 도로 → 지구 → 2차 도로 → 블록 → 필지 → 건물 파이프라인 구현.
- 도로 그래프, 폴리곤 유효성, 필지 frontage 검사 작성.

**완료 기준:** 단일 도시가 기능적으로 연결되며 도로 없는 일반 필지, 겹친 블록, 접근 불가능한 중심지가 없다.

### Phase 6 — 다양한 도시

- SettlementType과 CityProfile이 밀도, 도로 규칙성, 지구 구성, 건물 용도, 높이에 영향을 주게 한다.
- 기업 메가시티, 쇠퇴한 산업도시, 소도시 등 명확히 다른 샘플을 생성한다.

**완료 기준:** 같은 시드군에서도 도시들이 단순 색상 차이가 아니라 구조와 생활 데이터에서 구분된다.

### Phase 7 — 황무지

- 폐기된 기반 시설, 자원점, 작은 정착지, 세력권, 노마드 캠프, 무법자 활동도 구현.
- 위치 이유와 지역 상태를 보여 주는 디버그 정보 구현.

**완료 기준:** 도시 사이가 빈 노이즈 지형이 아니며, 콘텐츠의 존재·부재 모두 교통·자원·치안 데이터로 설명된다.

### Phase 8 — Streaming

- Active/Loaded/Unloaded 상태와 비동기 생성 작업 구현.
- 이동 방향 선행 로드, 캐시 예산, OpenGL 업로드 큐, floating origin 재배치 구현.
- 빠른 이동과 왕복 이동 스트레스 테스트 작성.

**완료 기준:** 장거리 이동에서 눈에 띄는 경계 틈, 중복 생성, 프레임 정지, 메모리 무한 증가가 없다.

### Phase 9 — 도시 생활

- 건물 주민·노동자·방문자 데이터와 영업시간 연결.
- Persistent/Simulated/Ambient NPC 계층 구현.
- 도로 그래프 기반 차량, 시간대별 통근·상업·치안 변화 구현.
- 도시·지구별 사회적 차이를 데이터로 표현.

**완료 기준:** 낮과 밤, 주거·업무·산업·유흥 지구에서 관찰 가능한 인구와 교통 패턴이 다르며, NPC 이동에는 출발지와 목적지가 있다.

### Phase 10 — Persistence

- WorldMetadata, 전역 상태와 ChunkDelta 저장·로드 구현.
- 파괴, 배치, 획득, NPC 상태, 지역 변화의 재적용 구현.
- 저장 손상 방지, 버전 검사, 왕복 및 마이그레이션 테스트 작성.

**완료 기준:** 수정하지 않은 월드 데이터는 저장하지 않아도 동일하게 재생성되고, 변경 사항만 정확히 복원된다.

---

## 금지하거나 피해야 할 접근

- 카메라 회전을 추가하거나 회전을 전제로 아트·입력·컬링 복잡도를 늘리지 않는다.
- 도시 생활보다 스카이라인, 과도한 수직성, 전체 도시의 입체적 과시에 우선순위를 두지 않는다.
- Chunk 단위에서 도시 위치, 주요 도로, 지구를 독립적으로 결정하지 않는다.
- 각 Chunk의 노이즈를 고립 생성해 경계가 끊기게 하지 않는다.
- 전역 RNG, 현재 시간, 실행 순서, 스레드 완료 순서에 결과가 의존하게 하지 않는다.
- 도시를 단순 원형 또는 동일한 격자 템플릿으로 만들지 않는다.
- 도시, 캠프, 무법자, 폐시설을 맥락 없이 균일 랜덤 배치하지 않는다.
- 건물을 먼저 무작위 배치한 뒤 도로를 억지로 연결하지 않는다.
- 모든 건물 내부를 미리 완전 생성하지 않는다.
- 전 세계의 모든 NPC와 차량을 개별 개체로 상시 시뮬레이션하거나 저장하지 않는다.
- 생성 데이터와 현재 런타임 상태를 하나의 가변 구조에 뒤섞지 않는다.
- 절차 생성된 기본 월드 전체를 저장 파일에 복제하지 않는다.
- 눈에 보이는 결과만 수동 확인하고 결정성, 경계 연속성, 그래프 연결성, 폴리곤 유효성 테스트를 생략하지 않는다.
- 성능 근거 없이 초기 단계부터 복잡한 렌더 효과와 최종 아트 제작에 집중하지 않는다.
- 특정 상용 게임의 저작물, 고유 명칭, 지도나 에셋을 복제하지 않는다. 장르적 영감만 사용하고 독자적인 세계와 자산을 만든다.

---

## Codex 작업 지침

1. 작업 전 이 문서를 요구사항의 단일 기준으로 읽고, 현재 Phase와 완료 기준을 명시한다.
2. 저장소의 기존 코드, 빌드 시스템, 테스트, 스타일 지침을 먼저 조사한다. 확인하지 않은 라이브러리나 엔진을 가정하지 않는다.
3. 요청받은 Phase보다 먼 기능을 성급히 구현하지 않는다. 다만 이후 시스템이 사용할 안정적인 인터페이스와 ID 계약은 설계한다.
4. 구현 계획은 데이터 입력, 결정적 변환, 출력, 캐시·수명주기, 실패 처리, 자동 테스트로 나눈다.
5. 알고리즘과 렌더링을 분리한다. 생성기는 가능한 한 OpenGL에 의존하지 않는 순수 데이터 결과를 반환하고, 렌더러가 이를 GPU 자원으로 변환한다.
6. 생성 규칙의 가중치와 임계값은 이름 있는 설정값으로 노출한다. 원인을 알 수 없는 매직 넘버를 여러 파일에 흩뿌리지 않는다.
7. 각 생성 단계에 디버그 오버레이 또는 텍스트 덤프를 제공한다. 높이, 바이옴, CityScore, 도시 영향권, 교통망, 지구, 도로 계층, NPC·교통 밀도를 개별 확인할 수 있어야 한다.
8. 결정성 테스트는 결과 객체 전체 비교 또는 안정적 해시로 작성한다. 멀티스레드 실행과 생성 순서 변경도 검증한다.
9. 공간 경계 테스트는 양수·음수 좌표, Chunk/Sector/Region/Macro Region의 네 변과 모서리, 큰 `int64` 좌표를 포함한다.
10. 그래프와 폴리곤에는 불변조건 검사를 둔다. 연결되지 않은 주요 도시, 잘못된 도로 간선, 자기 교차 폴리곤, 면적 0 블록, frontage 없는 일반 필지를 탐지한다.
11. 스트리밍 구현 시 CPU 생성, 논리 캐시, GPU 업로드, 활성 시뮬레이션의 수명주기를 분리하고 각각 메모리 예산과 계측값을 둔다.
12. 변경 저장은 안정적 ID를 기준으로 적용한다. 생성 배열 인덱스에 Delta를 연결하지 않는다.
13. 성능 최적화 전 프로파일링한다. 목표 프레임 시간, 활성 Chunk 수, 생성 대기 시간, CPU/GPU 메모리 예산은 프로젝트 설정으로 기록한다.
14. 새로운 요구가 이 문서의 확정 사항과 충돌하면 임의로 해석해 변경하지 말고 충돌 지점과 선택지를 사용자에게 보고한다.
15. 각 작업 완료 보고에는 변경 파일, 구현된 규칙, 실행한 테스트, 남은 위험 또는 다음 Phase의 선행 조건을 간결히 포함한다.

### 초기 프로토타입 표시 규약

최초 시각 검증은 단순 도형과 색으로 충분하다.

```text
회색    도로
검은색  건물
초록색  평야
갈색    황무지
파란색  강과 수계
빨간 점 도시
노란 점 작은 정착지 또는 캠프
```

화면에 현재 World/Chunk/Sector/Region/Macro Region 좌표, 월드 시드, 생성기 버전, 스트리밍 상태와 프레임·메모리 지표를 표시한다. 이 골격이 안정된 뒤 OpenGL 2.5D 표현, 건물 스타일, 조명과 사이버펑크 분위기를 단계적으로 강화한다.

### 최종 설계 원칙

예쁜 도시 하나를 손으로 만드는 것보다, **수백 개의 도시가 서로 다른 이유와 생활 구조를 가지고 생성될 수 있는 데이터 구조**를 먼저 만든다. 월드의 형태는 상위 계층이 결정하고, Chunk는 이를 재현하며, 런타임은 플레이어 주변에서만 삶을 구체화하고, 저장 시스템은 그 삶이 바꾼 흔적만 남긴다.
