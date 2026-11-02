# 지형 고도 시각화 실험

- 브랜치: `codex/terrain-elevation`, 기준: `main`의 `b4f8f45`.
- Phase 6 코드나 main 병합을 가져오지 않았다. 기존 월드 생성기와 좌표·이동 규칙은 유지한다.
- 기본 실행은 높이 모드다. H로 평면/높이를 전환한다. WASD·Shift·확대/축소·1~8 지형 색상 모드는 유지한다.
- 각 타일 꼭짓점의 실제 elevationMeters를 샘플링하고, 인접 타일은 같은 월드 꼭짓점 값을 공유한다.
  화면 오브젝트는 TerrainPatchActor를 통해 Scene Graph에 배치한다. 경사 방향 명암도 적용한다.
- 카메라 주변 고도를 기준으로 화면 높이를 계산하며, `180*tanh(고도차/180)`으로 표현 범위를 압축한다.
  가까운 지형은 거의 1m 단위지만 먼 고도 차이는 ±180m에 접근한다. 실제 고도 데이터를 변경하지 않는다.
  바다는 기본 생성기의 해수면 0m로 표시한다. 강은 개별 꼭짓점의 지형 고도를 따른다.
- 높이 모드의 도시·도로·경계선은 숨긴다. 아직 평면 기준 오브젝트를 올바른 고도에 붙이는 실험은 아니다.
  H로 끄면 기존 도시·도로가 다시 표시된다. C는 기존 도시 준비 요청이므로 도시 확인 시 H를 먼저 끈다.
- 동일 타일 창·LOD·표시 모드에서는 Actor와 지형 샘플을 다시 만들지 않는다. 화면 컬링은 높이 투영 후 수행한다.
  높이 변위 상한만큼 주변 샘플 범위를 늘린다. 캐시는 한 창만 보관하며, 경계 이동/확대 시 동기 재생성한다.
  전환 시 순간 비용, LOD 변경 시 외형 변화와 급경사의 painter 정렬 한계는 실행 확인이 필요하다.
- 플레이어는 화면 기준점 마커다. 이동 물리·경사 제한·충돌·등반·절벽 측벽은 미구현이다.
  카메라 기준 고도는 타일의 두 삼각형에서 보간하지만 높이 압축으로 마커와 표면에 미세한 차이가 날 수 있다.
- 기존 자동 실행 검증 모드는 기존 평면 경로를 유지한다. 이 검증으로 높이 화면을 검증했다고 판단하지 않는다.

## 확인할 항목

1. H 전환 시 높낮이·경사 명암이 달라지는지, 타일 사이가 벌어지지 않는지 확인한다.
2. 해안·산지에서 WASD/Shift 이동, 확대/축소, 원점 이동 후 표시와 프레임 멈춤을 확인한다.
3. H를 끈 뒤 도시·도로와 기존 지형 색상 모드가 정상인지 확인한다.
4. 현재까지 빌드·실행은 하지 않았다. 정적 점검과 수학 회귀 테스트 코드를 준비했다.

개발자 PowerShell에서 수학 검사만 별도로 실행할 수 있다(저장소 루트, 출력 폴더 선행 생성).

```powershell
New-Item -ItemType Directory -Force .build/terrain-elevation | Out-Null
cl /nologo /std:c++17 /EHsc /W4 Tests/TerrainReliefTests.cpp /Fe:.build/terrain-elevation/TerrainReliefTests.exe /Fo:.build/terrain-elevation/TerrainReliefTests.obj
& .build/terrain-elevation/TerrainReliefTests.exe
```

기존 로컬 IDE/빌드 산출물은 브랜치 전환 전 Git stash에 보관했다.
보관 메시지: `Preserve local IDE and build outputs before terrain experiment 2026-11-02`.
이번 브랜치에 자동 복원하지 않는다. Phase 6 소스는 기존 브랜치에 그대로 남아 있다.
