# Phase별 개발 브랜치 운영

- 각 Phase는 전용 브랜치에서 구현한다. 현재 Phase 6 작업 브랜치는 `codex/phase6`다.
- Phase 5는 `Phase5city`에 보존했다. 완료 근거는 `PHASE5_COMPLETION.md`, 현재 작업
  상태는 `PHASE6_STATUS.md`를 따른다. main 자동 병합은 하지 않는다.
- Codex는 작업 시작 시 현재 브랜치와 변경 내역을 확인하고 해당 Phase의 상태 문서를 읽는다.
- 현재 Phase의 미완료 작업을 이어서 수행하며, 검증 근거 없이 다음 Phase 완료를 선언하지 않는다.
- 다음 Phase를 시작할 때는 사용자가 준비한 브랜치를 우선 사용한다.
- 준비된 브랜치가 없으면 새 Phase의 전용 `codex/phase<n>` 브랜치를 만든다.
  현재 사용자가 만든 `Phase5city` 이름은 그대로 유지한다.
- `main` 병합은 사용자가 수행한다. Codex는 자동 병합하지 않는다.
- 변경 사항은 검토한 소스·테스트·문서만 선별해 현재 Phase 브랜치에 커밋한다.
  다른 채팅의 미커밋 변경도 먼저 비교·검토하고, 요청 범위에 해당하는 내용은 보존한다.
- 빌드·테스트 실행·게임 화면 확인은 기존 사용자 작업 방식에 따라 사용자가 수행한다.
  Codex는 테스트 코드와 실행 절차를 준비하고 정적 확인 결과와 실행하지 않은 항목을 구분한다.
  사용자가 특정 작업의 빌드·실행을 명시적으로 위임한 경우 해당 작업에 한해 수행한다.
- Phase별 변경 사항·생성기 버전·남은 작업은 `PHASE<n>_STATUS.md`에 기록한다.
- Visual Studio 상태 파일과 기존 빌드 산출물 변경은 소스 작업과 구분해 보존한다.
- 같은 체크아웃의 같은 중간 출력 폴더에 독립 빌드를 동시에 실행하지 않는다.
  별도 검증 빌드는 기존처럼 독립 `OutDir`/`IntDir`를 사용한다. `/FS`는 컴파일 PDB
  쓰기를 동기화하는 보완책이며 객체·추적 로그 등 다른 파일의 중복 쓰기를 방지하지 않는다.
  참고: [Microsoft /FS 설명](https://learn.microsoft.com/en-us/cpp/build/reference/fs-force-synchronous-pdb-writes?view=msvc-170).
