# Phase 5 최종 확인 기준

현재 브랜치: `Phase5city`, 내부 생성기 버전: 8.
2026-10-25 최종 검증을 완료했다. 근거는 [완료 기록](PHASE5_COMPLETION.md)을 따른다.
아래 절차는 후속 변경의 회귀 검증에도 사용한다.

## Phase 5에서 마무리할 항목

| 항목 | 준비된 검사 | 현재 근거 |
|---|---|---|
| 경계·중심지·지구·도로·블록·필지·건물 연결 | AuditCityLayout, 실제 대표 도시 통합 검사 | Debug·Release 통과, 구조 오류 0 |
| 도로 없는 필지·겹침·접근 불가 시설 없음 | 필지·블록 검사, AuditCityAccess | 버전 8 건물 접근 2963/2963, 공공 공간 3/3 |
| 주요 시설과 공원 배치 | 대표 도시 관찰 0, 본사 1·의뢰소 3 이상, 순회 대상 6종 | Debug·Release 통과, 관찰 0, Debug 13곳 화면 확인 |
| 동일 입력 재현 | 실제 대표 도시 입력 링크 순서 변경 후 fingerprint 비교 | 두 설정 통과, fingerprint 6090510711547106494 |
| 표시·이동 검수 | C/F3/F4, 확대·소수점 이동·출입구 표식 확인 | 화면 순회·확대 확인, 이동은 CPU 회귀 및 사용자 확인; 지속 홀드 검수와 구분 |

## 마지막 확인 순서

1. 저장소 루트에서 아래 CPU 검사를 각각 실행한다. 같은 설정을 동시에 실행하지 않는다.

   ```powershell
   .\Tests\VerifyPhase5.ps1 -Configuration Debug
   .\Tests\VerifyPhase5.ps1 -Configuration Release
   ```

2. `.build/phase5/<설정>/verification-summary.json`을 확인한다.
   state가 passed, stage가 complete여야 하며 completedChecks에는
   city-build/city-tests/movement-build/movement-tests 네 항목이 있어야 한다.
   running은 중단되거나 아직 실행 중인 상태이며 성공으로 보지 않는다.
   실패 시 stage·error와 logDirectory의 로그를 확인한다.
3. revision·branch·sourceChanges와 실행 시각으로 현재 코드의 결과인지 구분한다.
   수정 중 실행한 결과는 해당 미커밋 변경을 포함한다. 이 메타데이터는 소스 전체의
   암호학적 증명이나 자동 완료 판정은 아니다. 실행별 폴더에도 당시 요약이 보존된다.
4. 현재 앱을 빌드한 뒤 C로 진입한다. F4/Shift+F4로 시설을 순회하며 앞 도로 도착,
   노란 출입구 표식, F3 레이어 전환, 8·16 배율 이동을 확인한다.
5. 실패·누락을 수정한 뒤 위 근거를 모아 Phase 5 완료 여부를 기록한다.
   main 병합과 다음 Phase 브랜치 준비는 사용자 운영 방침을 따른다.

## 후속 범위

다양한 도시 구조는 Phase 6, 황무지 콘텐츠는 Phase 7, 장거리 스트리밍·메모리 예산은
Phase 8, NPC·차량·영업 생활은 Phase 9다. 실제 건물 출입·퀘스트·최종 아트도 이번
도로 그래프 접근 검사와 별개다. 이들을 Phase 5 완료 조건에 계속 추가하지 않는다.

최신 CPU 검사와 앱 빌드·실행 검증은 완료 기록에 정리했다. CPU 요약만으로 완료를 자동 판정하지 않는다.
