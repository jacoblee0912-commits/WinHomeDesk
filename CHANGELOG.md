## 0.4.14-preview — 2026-12-17

- 일반 서버 환경 설정과 선택 서비스 설정에 기존 연결 교체 옵션을 추가했습니다. 각각 기본값은 꺼짐입니다. 일반 서버는 저장 후 재시작하고 서비스는 설치·설정 저장으로 적용합니다.
- 같은 포트에서 새 접속의 인증에 성공한 뒤에만 기존 접속을 종료합니다. 인증 대기 및 암호 오류 시 기존 연결을 유지합니다. 이전 연결 정리가 끝나야 새 PC에 제어권이 넘어갑니다. 파일 전송이 중단될 수 있습니다.
- 로컬 FreeRDP로 기본 거절, 인증 대기 중 화면 수신, 암호 오류, 연속 교체와 재접속을 시험했습니다. 별도 PC 두 대의 RDCMan과 실제 서비스 보안 화면은 추가 확인이 필요합니다.
- 웹·오프라인 매뉴얼에 설정 순서, 자가 진단, AI 개발 프롬프트를 추가했습니다.

## 0.4.13-preview — 2026-12-14

RDCMan 연결 중 모니터링 PC에서 Excel 표를 같은 Excel에 붙였을 때 그림만 표시되는 문제를 줄이기 위한 변경입니다. 0.4.12의 중복 비교 후에도 증상이 보고됐습니다. 개별 PC의 원인이 확정되지는 않았습니다.

- 셀 형식(BIFF, XML Spreadsheet 등)과 유니코드 텍스트를 함께 받으면 원격 앱이 데이터를 요구할 때 셀 값을 한 번 읽어 재사용합니다. 원격 앱이 자동으로 읽는 경우도 있습니다. 그림 미리보기는 요청하지 않습니다. 서버에서 복사한 셀도 이름으로 식별되면 값만 보냅니다.
- 파일이 없고 유니코드와 DIB 또는 DIBV5가 함께 오면 셀 형식 이름이 없어도 텍스트를 우선합니다. 다른 앱의 혼합 복사에도 적용됩니다. 그림이 필요하면 캡처 도구로 이미지만 복사하세요. 그림 단독 및 파일 전송 방식은 유지했습니다.
- 서버 엔진이 직접 등록한 이미지나 빈 형식 목록이 모니터링 PC로 돌아가는 경로를 차단했습니다. 원격에 전달되는 탭·줄바꿈 구분 값에는 Excel 수식과 서식이 보장되지 않습니다. 수식·서식까지 옮길 때는 통합 문서 파일을 복사하세요.
- 일반 모드인 각 서버에서 기존 앱을 트레이로 완전히 종료하고 0.4.13 전체 ZIP을 새 폴더에 풀어 실행한 뒤 모든 대상 연결을 다시 맺습니다. 모니터링 PC에서 수식 포함 2×2 셀을 새로 복사해 같은 Excel의 Ctrl+V와 Ctrl+Alt+V에서 수식·값 선택이 보이는지 확인하세요. 원격 메모장에서도 행과 열 구분을 확인합니다.
- 현상이 계속되면 해당 RDCMan 연결의 Properties → Local Resources → Clipboard를 잠시 해제하고 재연결해 비교합니다. 이때 그 연결의 양방향 복사가 중지됩니다. 시험 후 다시 켜고 재연결하세요. 서버별 CLIPBOARD 로그에서 Unicode on demand 및 Unicode text rendered on demand 여부를 확인합니다. 복사한 내용이나 암호는 공유하지 마세요.
- 회귀 시험 64개 통과. 모의 서버 3대에서 즉시 요청 0건, 한 서버의 반복 읽기에 요청 1건을 확인했습니다. 격리 Windows 클립보드 시험 1개는 환경 제약으로 생략했습니다. 실제 RDCMan과 Excel 조합은 확인이 필요합니다. 서비스 모드의 클립보드는 비활성 상태입니다.

## 0.4.12-preview — 2026-11-12


사용자가 RDCMan 연결 중에는 같은 PC의 Excel 셀이 그림으로 붙거나 붙여넣기가 실패하고 연결을 끊으면 정상으로 돌아온다고 보고했습니다. 안전 모드 결과만으로 Excel 추가 기능 문제라고 확정할 수 없습니다.

- 0.4.10부터 수신 이미지를 변환한 뒤 중복 여부를 비교했는데, 변환으로 추가된 PNG/DIB나 변경된 바이트 때문에 되돌아온 원본 복사를 새 내용으로 판단할 수 있었습니다. 재등록 시 지원하지 않는 Excel 전용 형식이 사라질 수 있는 경로를 수정했습니다.
- 수신 원본 이미지 바이트도 보관해 원본과 변환본 양쪽으로 같은 내용인지 검사합니다. 같은 텍스트·이미지가 돌아오면 클립보드를 다시 등록하지 않아 로컬 앱의 셀·수식·서식 등 전용 형식과 소유권을 그대로 둡니다.
- 실제로 다른 이미지나 텍스트는 계속 반영합니다. 0.4.11의 브라우저용 직접 이미지 등록은 유지합니다. 원격 Excel 전용 형식 전체를 전송하는 기능을 새로 추가한 것은 아닙니다.
- 관련 Windows 서버에 **0.4.12 전체 ZIP**을 적용하고 기존 RDCMan 연결을 끊었다가 다시 연결합니다. Excel 셀을 반드시 새로 복사하고 같은 PC에서 Ctrl+V 및 Ctrl+Alt+V의 셀/수식/값 항목을 확인합니다. 네이버 이미지 붙여넣기도 함께 비교합니다.
- 임시 분리 시험은 문제 연결의 Clipboard 리디렉션을 끄고 재연결하는 방법입니다. 이때 해당 연결의 원격 복사·붙여넣기는 사용할 수 없습니다. Excel 추가 기능을 제거하거나 전역 Windows 클립보드 설정을 바꿀 필요는 없습니다.
- 57개 회귀 항목 통과. 실제 WIC 변환과 모의 클립보드 경계에서 세 연결이 같은 내용을 각각 10회 반환해도 앱 전용 형식이 보존되는지, 새 이미지·텍스트는 계속 게시되는지 확인했습니다. 실제 Excel UI 시험과 사용자 환경의 최종 해결 확인은 별도입니다. 격리 OS 클립보드 시험은 SKIP했습니다.

## 0.4.11-preview — 2026-11-11


서버 Chrome의 진단에서 HTML 없이 PNG(600×400)가 수신·표시됐고, 서버 Chrome에서 다시 복사한 뒤 네이버 블로그 붙여넣기에 성공한 것을 사용자가 확인했습니다. 접속 PC에서 실행했던 이전 진단의 HTML 차이는 서버 실패 원인의 증거가 아닙니다. 0.4.10의 변환 성공만으로는 직접 붙여넣기가 해결되지 않아 Windows 클립보드 등록 경로를 보완했습니다. 이 경로 차이가 네이버 실패의 확정 원인인 것은 아닙니다.

- 파일이 없는 수신 이미지는 PNG/DIB 데이터를 준비한 뒤 `OpenClipboard` → `EmptyClipboard` → `SetClipboardData`로 Windows 소유 메모리에 직접 등록합니다. 0.4.9의 `OleFlushClipboard` 확정 경로를 대체하며 PNG 재변환은 유지합니다.
- 파일 포함 객체는 이 경로에 들어가지 않습니다. 텍스트 단독 및 파일 스트리밍은 기존 방식입니다. 이미지와 함께 받은 텍스트는 함께 등록합니다.
- 잠금 획득 후에도 클립보드 변경 여부를 재검사합니다. 부분 등록 실패는 제한된 횟수로 복구하고, 사용자가 새 내용을 복사하면 복구를 취소합니다. 성공적으로 넘긴 메모리는 Windows가 소유합니다.
- 트레이에서 서버를 완전히 종료하고 **0.4.11 전체 ZIP**을 적용한 뒤 RDCMan을 재연결합니다. 이미지를 새로 복사하고 `image clipboard native-published (Windows-owned PNG/DIB ready)`가 나온 뒤 서버 네이버 본문에 바로 붙여넣습니다.
- 직접 붙여넣기가 계속 실패하면 진단 HTML을 **RDCMan 원격 화면 안의 서버 Chrome**에서 열어 비교하세요. 서버 진단 페이지의 **진단 결과 TXT 저장** 파일과 WinHomeDesk 로그는 서로 다른 자료입니다.
- 52개 회귀 항목 통과: WIC 변환, 직접 등록 경계의 재시도·부분 실패·새 복사 보호, 기존 텍스트/파일/COM/패킷 시험. Windows 클립보드 등록 API는 모의 경계로 검증했고 격리 OS 클립보드 시험은 SKIP입니다. 실제 서버 Chrome 재복사 성공은 확인됐지만 **0.4.11 직접 붙여넣기는 적용 후 확인 필요**입니다. 서비스 모드는 변경하지 않았습니다.

## 0.4.10-preview — 2026-11-11


사용자 시험에서 서버 Chrome의 진단 페이지에는 이미지가 표시됐고, 그 페이지에서 다시 복사한 이미지는 네이버 블로그에도 붙여넣어졌습니다. 0.4.9의 클립보드 메모리 확정만으로는 해결되지 않았습니다. 이 결과를 바탕으로 수신 이미지의 픽셀을 Windows 이미지 변환기(WIC)로 읽고 PNG를 새로 만드는 처리를 추가했습니다. Chrome과 같은 구현은 아니므로 새 서버 버전의 직접 붙여넣기는 적용 후 확인이 필요합니다.

- 일반 서버에서 파일이 섞이지 않은 수신 이미지에 자동 적용합니다. 진단 페이지에서 다시 복사할 필요가 없도록 한 변경이며 새 옵션은 없습니다.
- 새 PNG와 DIBV5는 투명도를 유지합니다. 구형 DIB 형식은 흰 배경으로 합성합니다. PNG를 우선 제공하고 이미지 메타데이터는 새 출력에 복사하지 않습니다. 색상 프로필·고비트 심도는 원본 그대로 보존되지 않습니다.
- PNG가 없거나 읽을 수 없으면 지원되는 DIB를 사용합니다. 전체 변환 실패나 크기 제한 초과 시 기존 형식을 유지합니다. 이미지 형식당 64 MiB, 합계 128 MiB 제한을 유지하며 디코딩할 픽셀 메모리도 제한합니다.
- 파일이 포함된 복사는 변환·메모리 확정 대상에서 제외합니다. 텍스트·파일 스트리밍과 최신 복사 우선 처리를 유지합니다.
- 서버를 트레이에서 완전히 종료하고 **0.4.10 전체 ZIP**으로 실행한 뒤 RDCMan을 재연결하고 이미지를 새로 복사합니다. `image normalized PNG+DIB`와 `image clipboard materialized`를 확인한 뒤 네이버 본문에 붙여넣습니다. 실패하면 진단 페이지에서 재복사한 결과 및 최신 로그를 비교하세요.
- 실제 WIC 디코딩/인코딩, 픽셀·투명도·DIB 배경색, 손상 데이터 대체·실패 보존, 재시도·중복 억제와 기존 회귀 시험 47개 항목을 통과했습니다. 격리 Windows 클립보드 시험은 환경 제약으로 SKIP했습니다. 진단 페이지를 통한 성공은 사용자 확인이며 **0.4.10 직접 붙여넣기 성공은 아직 미확인**입니다. 서비스 모드에는 적용되지 않습니다.

## 0.4.6-preview packaging update (2026-11-08)

## 0.4.9-preview — 2026-11-11


0.4.8에서 이미지 수신과 클립보드 등록은 완료됐지만 RDCMan 2.93 → 서버 Chrome 네이버 블로그에 붙여넣어지지 않는 사례가 보고됐습니다. 이 로그만으로 에디터 내부의 실패 원인까지 확정할 수는 없습니다.

- 파일이 섞이지 않은 이미지 복사는 수신 후 `OleFlushClipboard`로 실제 데이터를 Windows 클립보드 메모리에 확정합니다. 붙여넣는 앱이 나중에 원격 데이터 객체를 호출하는 의존성을 줄입니다.
- 일시 점유 시 캐시로 제한된 횟수만 재시도하며, 사용자가 새 내용을 복사하면 이전 확정 작업은 취소합니다. 파일 복사는 기존 스트리밍을 유지하고 강제로 확정하지 않습니다.
- 로그의 `image-render`는 데이터 요청 형식·매체·결과, `image clipboard materialized (Windows-owned data ready)`는 Windows 메모리 확정 성공입니다. 이미지 내용은 기록하지 않습니다.
- 서버를 트레이에서 종료하고 0.4.9 전체 ZIP으로 실행한 뒤 RDCMan을 재연결합니다. 웹 이미지를 새로 복사하고 로그의 확정 성공을 확인한 뒤 에디터 본문에 Ctrl+V로 붙여넣습니다. 계속 실패하면 같은 이미지를 서버 그림판에 붙여넣어 브라우저·에디터 경로와 구분하고 당시 로그를 확인하세요.
- 자동 시험은 확정 재시도, 최신 복사 보호, 파일 스트리밍 제외와 기존 이미지·텍스트·파일 시험입니다. 격리 Windows 클립보드 생성이 거부되어 실제 OS 게시 시험은 SKIP됐습니다. 네이버 블로그에서 해결됐다는 실제 사용자 확인은 아직 필요합니다.


## 0.4.8-preview — 2026-11-11


일반 서버의 기존 클립보드 옵션에 양방향 이미지 전송을 추가했습니다. 별도 설치나 RDCMan 보정은 필요하지 않습니다.

1. 서버를 트레이 메뉴에서 완전히 종료하고 0.4.8 전체 ZIP을 새 폴더에 풉니다. EXE만 교체하지 마세요.
2. 환경 설정의 **텍스트·이미지·파일 복사/붙여넣기**와 RDCMan의 **Local Resources → Clipboard**를 켜고 재연결합니다.
3. 캡처 도구에서 작은 화면 영역을 복사하거나 이미지 편집기의 복사 기능을 사용합니다.
4. 반대 PC의 그림판 또는 이미지 붙여넣기를 지원하는 앱에서 Ctrl+V를 누릅니다. 반대 방향도 같은 방법으로 시험합니다.

- 지원 전송 형식: DIB, DIBV5, 이름으로 협상한 PNG. 캡처나 앱이 이 형식을 제공해야 합니다. PNG와 DIBV5의 알파 데이터는 변환 없이 전달하며 최종 표시와 투명도는 붙여넣는 앱에 따라 달라집니다.
- 이미지 픽셀을 파일 탐색기에 바로 붙여넣어 새 파일을 만드는 기능은 아닙니다. 파일을 보내려면 기존 파일 복사를 사용하거나 그림판에 붙여넣고 저장하세요. 브라우저에서는 ‘이미지 주소 복사’가 아닌 ‘이미지 복사’를 사용합니다.
- 이미지 형식 하나당 최대 64 MiB, 이미지 형식 합계 128 MiB입니다. PNG는 헤더상 디코딩 크기도 제한하며, 비압축 DIB의 행 길이·픽셀 수·색상 마스크를 검사합니다. 임베디드/연결 색상 프로필 DIB와 압축 DIB는 지원하지 않습니다. 큰 이미지는 영역을 줄이거나 파일로 보내세요.
- 이미 받은 데이터 재사용, 동일 이미지 동기화 억제, 일시 점유 재시도, 최신 로컬 복사 우선 처리를 적용합니다. 이미지가 클 때는 전송이 끝날 때까지 기다립니다.
- 검증: 이미지 원본 바이트 보존, PNG 형식 ID 변환, 투명 DIBV5, 16 MiB 초과 데이터, 크기/손상 검사, 이미지 재시도·중복 억제, 기존 텍스트/파일/COM 및 실제 cliprdr DLL 패킷 시험. 격리 Windows 클립보드를 만들 수 없어 실제 OS 게시 시험은 SKIP했습니다. 실제 두 PC의 앱별 붙여넣기와 다중 RDCMan 연결은 추가 확인이 필요합니다.
- 계속 실패하면 작은 캡처로 먼저 시험하고 클라이언트 버전·복사한 앱·붙여넣는 앱·방향 및 CLIPBOARD 로그를 기록하세요. 로그에는 이미지 내용이 포함되지 않습니다. 서비스 모드는 여전히 클립보드를 지원하지 않습니다.


## 0.4.7-preview — 2026-11-08


- 새 복사 알림이 와도 이미 수신한 텍스트 객체는 계속 읽을 수 있습니다. 아직 처리 중인 송신 요청의 스냅샷도 유지합니다.
- 현재 클립보드와 동일한 텍스트만 수신하면 다시 게시하지 않아 반복 동기화를 줄입니다.
- 클립보드 일시 점유 시 캐시된 데이터를 자동 재시도합니다. 새로운 로컬 복사가 발생하면 이전 재시도는 취소합니다.
- 늦은 형식 응답은 폐기하고 최신 요청을 다시 시도합니다. 응답이 영구히 오지 않으면 안전을 위해 재연결이 필요할 수 있습니다.
- 각 서버에 전체 ZIP을 적용하고 기존 연결을 끊었다가 다시 연결하세요. EXE만 교체하면 엔진 수정이 반영되지 않습니다.
- 검증 범위: 모의 다중 피어·중복 알림·일시 점유·새 복사 우선·늦은 응답, 기존 파일/COM/실제 cliprdr DLL 패킷 회귀 시험. 실제 여러 PC에서 RDCMan 동시 연결 검증은 별도로 필요합니다. 서비스 모드의 클립보드 지원 범위는 변경하지 않습니다.


- Bundle the complete offline web manual and AI guide in every current release package, with a root Manual.html entry point.
- Block packaging when the reviewed manual is missing, altered, or does not match the final executable/version.
- Record the ongoing documentation and hosted-manual update requirement in AGENTS.md.

## 0.4.6-preview

- Replace the separate merge button with multi-select, additive Load RDG and the existing Save RDG workflow.
- Preserve edits and source settings across repeated imports, skip already-loaded files and reject invalid batches without changing the table.
- Save multiple source documents with isolated group inheritance and collision-safe credential profiles.

## 0.4.5-preview

- Retain original RDG XML and group hierarchy when loading and saving lists; edit only changed fields instead of regenerating display and connection defaults.
- Verify server settings and effective inherited sections when merging RDGs. Preserve original Smart sizing, dimensions, color depth, gateway and resource settings.
- Keep opaque encrypted credentials; clear an old password only when its username/domain is edited.
- Add regression coverage for inherited/overridden display settings, roundtrip XML, moved/new/deleted rows and duplicate source endpoints.

﻿# 개발 이력

배포 안내와 현재 소스를 기준으로 정리한 이력입니다. 이전 대화 전체나 개인 로그를 공개하지 않으며, 과거 커밋을 인위적으로 재현하지 않습니다.

## 0.3.7-local (2026-11-03)

- Lock incoming file selections when negotiated, tag size/range requests, and unlock after OLE object/stream release; preserve legacy untagged requests.
- Service COM apartment calls while awaiting clipboard responses; retain bounded waits, cancellation and single-request serialization.
- Log unmatched file replies; test real cross-apartment COM waits and DLL lock/tagged-read/unlock packets. User confirmed successful text/file transfer with RDCMan 2.93 after the 0.3.7 update.

## 0.3.6-local (unpublished)

- Receive files with optional descriptor sizes using FILECONTENTS_SIZE; honor FD_ATTRIBUTES and permit empty directory streams.
- Add file request/read failure diagnostics without logging names or contents.
- Add size-query and stream regression tests plus real cliprdr DLL wire checks. Actual client-to-server Explorer retesting remains required.

## 0.3.5-local (Windows, unpublished)
- 수신 텍스트/파일 목록 선검증 및 OLE 콜백의 네트워크 대기 제거
- 최초 클립보드 경합 및 수신 게시 중 재전송 방지, 새 로컬 복사 보존
- 파일 조각 시간 초과가 다른 수신을 영구 차단하지 않도록 수정
- 늦은 형식 응답 분리, Explorer FileContents 형식 조회 호환, 수신 진단 추가
- DLL 실제 패킷 생성/분할 응답 처리와 시간 초과/캐시/경합 회귀 시험 추가

## 0.3.4-local (Windows, unpublished)
- 인증된 RDP 세션의 cliprdr 채널에 Unicode 텍스트 및 파일·폴더 복사 구현
- 전용 STA/OLE 스레드, IDataObject/IStream 부분 읽기, 복사 전용 동작
- 파일 목록 잠금·경로 검증·메모리 한도·시간 초과·진행 중 요청 취소
- 환경 설정 클립보드 사용 옵션, 새 RDP/RDG 클립보드 기본 활성화
- 모니터별 연결에서는 첫 번째 연결이 클립보드 공유 담당
- 프로토콜/COM 및 회귀 시험 통과. 두 PC의 실제 RDCMan 붙여넣기는 미검증
- [한국어 안내](docs/CLIPBOARD.ko.md) / [English](docs/CLIPBOARD.en.md)

## 0.3.3-local (Windows source snapshot, 2026-11-03)
- 환경 설정에서 예약 작업 없음(0x80070002)의 FileNotFoundException 매핑 처리
- GDI 캡처에서 CAPTUREBLT 제거, 프레임/입력마다 디스플레이 모드를 조회하던 경로 제거
- 보이지 않는 WM_DISPLAYCHANGE 감지 창과 USER32 좌표 확인으로 배치 변경 시 중지 유지
- 동일 설정 오류 주입, 이벤트 감지 및 모드 재조회 없는 배치 확인 회귀 시험

## 0.3.2-local (Windows, unpublished)
- 모니터별 개별 연결: 장치별 H.264 캡처·입력 좌표, 연속 포트, RDG 자동 생성
- 여러 엔진의 일괄 시작/중지, 포트 충돌과 예기치 않은 종료 시 정리
- 첫 번째 연결만 소리 전송, 포트별 인증서 지문, 트레이/자동 시작 연동
- 기존/새 Microsoft RDP 엔진으로 가로 2개와 세로 1개 모니터 동시 전송 확인
- [설치 및 개별 창 사용 안내](docs/WINDOWS_MULTIMONITOR.ko.md)

## 0.3.1-local (Windows, unpublished)
- 모니터 범위 선택·저장·동의·진단 UI와 한국어/영어 안내
- Windows 엔진의 다중 DXGI/GDI 캡처, 음수 좌표 입력 변환, 원점 (0,0)의 단일 RDP 캔버스
- RDCMan H.264 전체 화면 전송 및 인코더 패딩 크기 한도 처리
- RDG 화면 맞춤 설정, 기존 설정/암호 보호 유지
- 자세한 시험과 제약: [Windows 안내](docs/WINDOWS_MULTIMONITOR.ko.md)

## 0.3.0
- 한국어/영어 UI 선택, 즉시 적용 및 선택 저장
- 설정·그룹 관리·오류 안내·성능 표시의 280개 문구 번역
- 서버 재시작 없이 언어 변경, 접속 정보와 사용자 입력 보존
- 한국어/영어 README·사용 안내·빌드 설명
- Native RDP engine and Korean input-fix module unchanged from 0.2.9

## 0.2.9
- 작업 스케줄러를 이용한 선택적 관리자 권한 로그인 자동 실행
- 현재 사용자 UAC 승인, 일반 자동 실행과의 전환·해제, 실패 시 복원
- 창 제목에 현재 실행 권한 표시
- 실제 작업 등록·재로그인 시험은 제작 환경 접근 제한으로 미검증

## 0.2.8
- RDCMan 3.22 한글 입력 보정 실행을 WinHomeDesk에 통합
- 내장 모듈 추출, 실행 경로 저장, 보정 로그 확인
- RDCMan 원본 수정 및 구 엔진 강제 전환 없이 새 엔진 유지

## 0.2.7
- 구현되지 않은 UDP multitransport 지원 광고를 제거하여 RDCMan 3.22 초기 연결 대기 수정
- 실제 앱의 Shortpath 초기화 조건을 반영한 연결 시험

## 0.2.6
- 앱 계정의 NLA/CredSSP/NTLMv2 인증과 기존 TLS 경로 호환
- 연결별 인증 상태와 오디오 재접속 처리 개선

## 0.2.4 - 0.2.5
- SurfaceDesk에서 WinHomeDesk로 제품 이름 변경
- 한영키 및 오른쪽 Alt 매핑과 입력 진단 개선

## 0.2.1 - 0.2.3
- GPU AVC420 인코딩과 CPU 대체 경로
- 인코딩 작업과 입력 처리를 분리해 입력 대기 완화
- 시스템 오디오의 샘플링·패킷·타임스탬프 및 재생 확인 처리 개선

## 초기 SurfaceDesk
- Windows Home용 독립 RDP 데스크톱 공유 구현
- DirectX/GDI 캡처, 화면 축소, 전송 방식·FPS 설정과 성능 계측
- 최신 화면 우선 처리, 트레이와 로그인 자동 실행
- RDP 저장, RDCMan RDG 그룹 관리 및 RDP 가져오기
