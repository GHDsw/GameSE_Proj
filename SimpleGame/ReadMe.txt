기업 도시 — 절차적 생성 프로토타입

현재 구현 기준: Doc/PROCEDURAL_CITIES.txt
구역 배치 최신 기준: Doc/CITY_DISTRICTS.txt (부촌·빈촌·국가시설·기업시설).
다중 블록 생성 최신 기준: Doc/CITY_BLOCK_GENERATION.txt (36블록, 222동, 양쪽 생활시설).
공원·시야 최신 기준: Doc/CITY_VISIBILITY.txt (부촌 블록 공원, 219동, 카메라 확대, 앞쪽 건물 숨김).
기존 제9도시의 고정 배치와 실내를 제거하고 새 도시 생성기로 대체했습니다.
월드 > 시드 기반 기업 도시 > 용도별 건물 내부로 이동합니다.
모든 월드 도시 거점에서 E로 입장할 수 있습니다.

코드 구성
- NpcSprite.cpp/.h: 도형 기반 NPC 앞·뒤 스프라이트와 구역별 의상 조합.
- Actor.cpp/.h, SceneGraph.cpp/.h: 오브젝트 소유, 부모·자식 변환, 순회와 충돌.
- SceneActors.cpp: 캐릭터·표시·효과의 Actor 상태 동기화. Doc/ACTOR_SCENE_GRAPH.txt 참고.
- ProceduralWorld.cpp/.h: 타일 월드, 청크 스트리밍과 탐색 기록.
- CityGenerator.cpp/.h: 도시 배치, 시설, 외관, 실내, 거리 인구와 의뢰 소속.
- MapSystem.cpp/.h: 맵 계층과 출입.
- TutorialGame.cpp/.h: 이동, 충돌, 상호작용과 의뢰 진행.
- Renderer.cpp/.h: 2.5D 장면, 한글 UI, 비, 블룸과 톤 매핑.

조작
WASD 이동 / Shift 누른 채 달리기 / E 상호작용 / 숫자 키 대화 선택 / Esc 메뉴 / P 후처리 비교.
NPC 외형 및 달리기 구현 범위: Doc/NPC_SPRITES.txt.
집을 나가 의뢰소에서 의뢰를 받은 뒤 같은 도시의 공방에서 모듈을 확보하고
의뢰를 준 픽서에게 돌아갑니다. 황색 표시는 목표 방향이며 장애물 우회 경로는 아닙니다.
도시 남쪽 중앙 출구에서 월드로 이동합니다.

범위
부촌·빈촌 각각 의뢰소 2곳, 병원·장비 백화점·주거동·공방·공원/쉼터 1곳을 보장합니다.
기업시설은 부촌 내부, 국가시설은 두 구역의 경계에 배치합니다. 중앙 시설은 외관만 존재합니다.
치료와 구매는 안내만 있으며 기능은 미구현입니다.
현재 의뢰는 기업별 소개가 붙는 공통 모듈 회수 의뢰입니다.
군인·시민·로봇은 단순 왕복 이동하며 전투나 생활 AI는 없습니다.
월드 기록은 실행 폴더의 Saves/world-v1.txt에 저장됩니다.
도시 배치는 해당 월드 시드에서 재생성되며 의뢰·플레이어 상태는 저장하지 않습니다.

빌드와 실행 확인은 사용자가 진행합니다.
SimpleGame.sln / Debug 또는 Release / x64.
호환 OpenGL 3.0, GLEW, freeglut, Windows GDI 한글 텍스트를 사용합니다.
