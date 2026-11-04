# 대륙형 월드 변경 및 검증

2026-11-04, `codex/phase6`. main 병합 없음. 실험 브랜치 보존.

## 적용한 코드

| 파일 | 역할과 변경 |
|---|---|
| SimpleGame/World/Terrain.h, Terrain.cpp | 지형 v5. 262km 대륙 노이즈의 비중을 높이고 해안 세부 비중 축소. 산악 지대 밖은 대륙 높이만 적용. 산악 마스크 안에서 침식 성향·32km×4km 능선·세부 높이 합성. 고정 32m 셀, 24m 단차, 수위/절벽 질의 |
| SimpleGame/World/TerrainReliefView.h/.cpp, TerrainRenderMath.h | Actor/Scene Graph 지형 표시, 수직 측벽·고도 깊이 판정, 비동기 메시 생성, 원본 샘플 캐시, GPU 메시와 가시 배치 재사용, 이동/원거리 LOD |
| SimpleGame/Renderer.h/.cpp, RendererQuad.cpp, Shaders/SolidRect.vs/.fs | 정점 색상·깊이 변환, GPU 메시 업로드와 다중 범위 그리기, 범위별 draw count. 셰이더는 BOM 없는 UTF-8 |
| SimpleGame/World/TerrainSurvey.h, TerrainDebugView.h/.cpp | 평원/산악/계곡/해안/바다 표본 탐색과 대륙성·산악 지대 표시 |
| SimpleGame/World/CityPlacement.h/.cpp | 입지 v2, 가까운 수중/절벽 제외. 기존 광역 경사 점수 유지 |
| SimpleGame/World/CityLayout.h/.cpp, CityStreets.cpp | 내부 v13, 9점 고도 검사로 단차를 가로지르는 도시 셀 제외. 실제 블록이 없는 지구의 최소 루프 보완 |
| SimpleGame/World/Transport.h/.cpp | 교통 v16, 기존 산악 비용에 산악 지대 비용 반영. 기존 캐시·경로/수면 판정 유지 |
| SimpleGame/SimpleGame.cpp, SimpleGame.vcxproj/.filters | 기존 도시 진입·연속 이동 유지, 새 보기/조작 연결, 1초 간격 진단, 새 파일 등록과 UTF-8 컴파일 |
| Tests/ContinentalTerrainTests.cpp, VerifyContinentalWorld.ps1 | 분포·연속 육지·단차·재현성·입지·이동·교통 검사 |
| Tests/TerrainTests.cpp, CityPlacementTests.cpp, CityLayoutTests.cpp, TransportTests.cpp | 과거 입지 스냅샷은 구버전으로 명시, 새 절벽 부지 거부 검사, 새 대표 도시 회귀. 빈 지역은 계획 캐시 조회 전에 반환하므로 캐시 적중을 요구하지 않되 지문 동일성은 유지 |

## 검증

- Debug/Release 앱 빌드: `.build/continental-world`로 분리.
- `Tests/VerifyContinentalWorld.ps1`: 지형, 대륙 표본, 입지, 이동, 교통 검사 통과.
- `Tests/VerifyPhase6.ps1 -Configuration Release`: 도시 블록·필지·건물·공공 공간·이동 통과.
  새 기본 대표 도시 2895058966680422169: 구조 오류 0/관찰 0,
  건물 도로 접근 1791/1791, 공공 공간 3/3, 확인 지점 13개.
- Debug OpenGL 실행에서 초기 평원, F6 평원/산악/해안, H 평면 전환, C 도시 진입을 확인했다.
  최종 도로 보완 전 화면에서 관찰 1건을 발견했고 이후 CPU 회귀로 0건을 확인했다.
  전체 맵·모든 시드·고속 이동 장시간 성능을 보증하는 검사는 아니다.

기본 시드의 128×128 표본, 간격 16,384m, 약 2,097km 사각 범위:

- 육지 8,045/16,384개.
- 산악 지대 값 0.01 미만의 육지 표본 5,543개: 육지의 약 69%.
- 산악 지대 값 0.05 초과의 육지 표본 2,329개: 육지의 약 29%.
- 4방향 연결 육지 성분 12개, 최대 성분 3,896개.
- 최대 성분의 경계 상자 약 1,524×1,491km.

이는 거친 유한 표본의 통계다. 정확한 면적이나 전역 연속성을 뜻하지 않는다.
원거리 도형은 표시용 대표 샘플이며 실제 지형 셀을 변경하지 않는다.

## 다음 연결 작업

1. 도시 지면·도로·건물 기초의 높이를 같은 지형 질의로 통합한다. 현재 도시 화면은 평면 진단 보기다.
2. 절벽 충돌·경사로·교량/터널을 별도 표현하고, 도로를 32m 단차 기준으로 검사한다.
   이번 산악 비용과 도시 9점 검사는 실제 통행 가능성이나 전체 부지의 무절벽 보장이 아니다.
3. 수계는 대륙/고도에 종속하는 강·호수로 다시 설계한다. 새 지형에서 과거 독립 강 등고선은 사용하지 않는다.
4. 여러 시드와 더 넓은 범위를 사용자 검토 후 조정한다. 침식 성향은 제어 노이즈이며 물리 침식 시뮬레이션이 아니다.
