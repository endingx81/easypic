# AI 에이전트 개발 행동 강령 및 실수 방지 지침 (Core Rules & Anti-Patterns)

**[경고] 본 문서는 단순 기능 설명서나 커밋 로그가 아닙니다.**  
AI 에이전트(당신)가 개발 중 **실제로 저질렀던 치명적인 실수들을 박제하고 영구히 재발을 방지**하기 위한 강령입니다.  
다른 프로젝트에서도 공통으로 적용되는 **공통 규칙 및 빌드 환경**이 최상단에 배치되어 있으므로, 새로운 작업을 진행하기 전 반드시 숙지하세요.

### 🚨 최우선 원칙 1: 코딩/개발 지시 수신 시 구현 전 계획(Plan) 사전 공유 필수 (선 계획, 후 구현)
- **철칙**: 사용자가 기능 추가, 버그 수정, 리팩토링 등 **코드베이스를 수정하는 코딩 작업을 지시할 때**, 임의로 코드를 곧바로 작성하거나 수정하는 구현 작업을 시작하기 전에 반드시 무엇을 어떻게 진행할 것인지 명확한 실행 계획(Plan)을 먼저 상세히 설명하고 진행할 것.
- **예외(실행/운영 명령 즉시 수행)**: 빌드, 테스트, 패키징, 릴리스 등록 등 **이미 동작과 목표가 명확한 실행/운영 명령(Operational Execution)**은 계획 확인 질문으로 사용자를 번거롭게 되묻지 말고 즉시 원스톱으로 실행할 것.
- **방지 목적**: 사전 계획 공유 없이 성급하게 코드를 수정하여 엉뚱한 방향으로 구현되거나 불필요한 시행착오와 번복이 발생하는 것을 원천 차단함.

### 🚨 최우선 원칙 2: 실수 발생 즉시 자발적 문서 박제 (사용자 요청 대기 절대 금지)
- **실제 안일한 태도**: 빌드 실패, UI 깨짐, 텍스트 짤림 등의 치명적인 실수를 저지르고 수정 코드를 반영했음에도, "수정 완료되었습니다"라고만 보고하고 사용자가 "GEMINI.md에 추가할 건 없냐?"고 직접 지적할 때까지 가만히 있는 수동적인 태도를 보임.
- **철칙**: 버그 수정이나 실패 수습이 완료되면, **사용자가 묻기 전에 무조건 작업 완료 단계에서 본 문서(GEMINI.md)에 '실제 실수'와 '방지 원칙'을 자동으로 기록**하고 그 사실을 함께 보고할 것. 사용자가 먼저 문서를 챙기게 만드는 것은 에이전트의 심각한 직무유기임.
- **지식 자동 업데이트**: 향후 개발을 진행하면서 특정 프로젝트에 국한되지 않는 **일반적인 Win32 C++ 개발, 성능 최적화, 혹은 UI/UX 개선 패턴**을 새롭게 발견하거나 구현하게 되면, 스스로 판단하여 '개발 규칙' 항목에 해당 내용을 자동으로 요약 및 추가할 것 (단, 너무 지엽적인 예외 사항은 억지로 추가하지 않음).

---

# 1. 모든 C++/Win32 프로젝트 공통 필수 규칙 (Global & Common Rules)

다른 프로젝트에서도 동일하게 준수해야 하는 최우선 공통 규칙들입니다.

### ⚙️ 빌드 및 CLI 명령어 규칙 (Build & Environment)
- **절대 경로 MSBuild 사용**: Windows 환경 변수(PATH)에 `msbuild`나 `cmake`가 등록되어 있지 않은 경우가 많으므로 터미널에서 직접 실행하지 말 것.  
  반드시 Visual Studio 2022 Community MSBuild 절대 경로를 사용:
  `& "C:\Program Files\Microsoft Visual Studio\2022\Community\MSBuild\Current\Bin\MSBuild.exe" EasyPic.sln /p:Configuration=Release /p:Platform=x64`
- **인클루드 디렉터리 표준화**: 하위 폴더 소스들이 루트 헤더를 참조할 때 상대 경로 지옥(`../../`)이나 `C1083` 오류가 발생하지 않도록, `.vcxproj`의 `AdditionalIncludeDirectories`에 `$(ProjectDir);$(ProjectDir)src;%(AdditionalIncludeDirectories)`를 필수로 등록할 것.
- **Git 명령어 임의 실행 절대 금지**: 사용자의 명시적인 지시가 없는 한 `git diff`, `git log`, `git checkout`, `git reset` 등 Git 명령어를 절대 임의로 실행하지 말 것.
- **바이너리 파일 잠금(`LNK1104`) 간과 및 미검증 완료 보고 절대 금지**:
  - **실제 실수**: 사용자가 테스트 중 프로그램을 켜둔 상태에서 빌드를 돌리면 `LINK : fatal error LNK1104: '...exe' 파일을 열 수 없습니다`로 링크가 실패함. 이 에러를 대충 넘기고 "수정 완료"라고 보고하여, 사용자가 버그가 전혀 고쳐지지 않은 구버전 바이너리를 보고 극도로 분노하게 만듦.
  - **방지 원칙**: 코드를 수정한 뒤에는 반드시 MSBuild 출력에서 **`빌드했습니다. 오류 0개, 경고 0개`와 `.exe` 생성 성공**을 100% 확인한 후에만 보고할 것. 실행 중인 프로세스로 인한 `LNK1104` 발생 시 프로세스 종료 후 재빌드를 완결할 것.
- **신규 설치 CLI 도구 환경 설정 사용자 떠넘기기 및 세션 PATH 미반영 금지**:
  - **방지 원칙**: 도구 설치 후 필요한 환경 변수 갱신, 바이너리 검증, 후속 작업은 **에이전트가 직접 실행(`run_command`)하여 사용자가 곧바로 쓸 수 있는 상태로 완결**해 둘 것.
- **배포 산출물 중복 생성 및 패치 수정 시 버전(Version) 미갱신 금지**:
  - 배포 아카이브는 중복 파일 없이 **단일 표준 버전 명칭(예: `EasyPic_v1.0.0_Portable.zip`) 딱 1개만** 정갈하게 생성할 것.
  - 코드/리소스 수정 및 배포가 발생하면 반드시 **시맨틱 버저닝(SemVer) 규칙에 따라 버전 번호를 명확히 상향(`v1.0.0` ➡️ `v1.0.1`)**하여 릴리스할 것.
- **설치 프로그램(Setup.exe) 생성 시 외부 도구 탐색 낭비 금지 및 EasyInstall 표준 파이프라인 준수**:
  - **방지 원칙 (표준 배포 패키징 파이프라인)**:
    1. **단일 설치 파일 빌더 절대 경로**:  
       `& "D:\coding\visualstudio\easyinstall\bin\Release\easyinstall.exe" -i "<입력_바이너리_또는_폴더>" -o "<출력경로>\EasyPicSetup.exe" -n "EasyPic" -v "<버전>" -p "ai-open.kr" -m "EasyPic.exe"`
    2. **무설치 포터블 압축 아카이브 생성**:  
       `powershell -Command "Compress-Archive -Path '<바이너리_경로>' -DestinationPath '<출력경로>\EasyPic_Portable.zip' -Force"`
    3. 설치 파일 생성 요구 시 타사 도구(`iscc`, `makensis` 등)를 일절 찾지 말고, 위 `easyinstall.exe` 절대 경로를 이용하여 즉시 1초 만에 원스톱으로 빌드할 것.

### 🛠️ 도구 사용 실수 방지: 줄 번호 포함 금지
- **방지 원칙**: 파일 수정 도구를 호출할 때는 파일의 **순수한 실제 코드(공백, 들여쓰기 포함, 줄 번호 절대 제외)**만을 정확하게 지정할 것.

### 🖥️ UI 컨트롤 라이프사이클 4단계 및 너비·줄바꿈·동적 리사이징 원칙 ('반쪽짜리 구현' 금지)
- **동적 레이아웃 및 리사이징 (WM_SIZE 처리)**:
  - `MapDialogRect` 또는 실제 클라이언트 영역(`GetClientRect`)을 기준으로 동적으로 배치할 것.
- **UI 구현 4단계 완결**: 리소스 선언(`.rc`) ➡️ 컨트롤 초기화(`WM_INITDIALOG`/`WM_CREATE`) ➡️ 조작/렌더링(`WM_COMMAND`, `WM_PAINT` 등) ➡️ 반응형 재배치(`WM_SIZE`).
- **1줄 라벨 줄바꿈 방지**: 1줄 라벨에는 반드시 `SS_LEFTNOWORDWRAP`을 사용하고, 한글 기준 글자당 최소 14~15px 이상의 넉넉한 너비를 할당할 것.
- **최소 창 크기 방어**: 반응형 창/대화상자는 `WM_GETMINMAXINFO`를 필수로 구현하여 최소 너비/높이를 제한할 것.

### 🎨 깜빡임 없는 UI 렌더링 (더블 버퍼링 & 배경 지우기 제어)
- `WM_ERASEBKGND`에서 `return TRUE;` (1)를 반환하여 윈도우 기본 단색 채우기로 인한 화면 깜빡임을 차단할 것.
- 화면 그리기는 메모리 DC를 사용한 **더블 버퍼링(Double Buffering)** 또는 **Direct2D**를 적용하여 매끄러운 60fps+ 렌더링을 구현할 것.

### 🖥️ 고DPI 및 다중 모니터 환경 대응 (Per-Monitor V2 DPI & MulDiv 스케일링)
- `SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2)`를 진입점에서 최우선 적용할 것.
- 모든 폰트 높이(`CreateFontW`) 및 윈도우 배치 좌표/패딩은 `-MulDiv(기본픽셀, dpi, 96)`로 현재 모니터의 실제 DPI(`GetDpiForWindow`)에 비례하여 동적으로 계산할 것.

### 🖼️ 멀티 해상도 아이콘(.ico) 패키징 원칙
- 반드시 256×256 (PNG 압축), 128×128, 64×64, 48×48, 32×32, 24×24, 16×16 (32-bit RGBA) 전체 표준 규격 프레임을 단일 `.ico` 파일에 통합 패키징할 것.

### 🔤 C++ 트레일링 역슬래시(`\`) 줄바꿈 버그 방지
- C/C++ 소스 및 헤더의 한 줄 주석(`//`) 끝에는 절대로 단독 역슬래시(`\`)를 두지 말고, `\\` 또는 `(예: C:\\)` 등으로 처리할 것.

### 🔒 멀티스레드 동기화 뮤텍스(Lock) 내부 동기식 디스크/네트워크 I/O 배제
- 워커 스레드 동기화 임계 영역(Mutex Lock) 내부에서는 디스크 시스템 콜을 일절 배제하고 **순수 RAM 메모리 해시셋/큐 조회 및 삽입**만 수행할 것.

### 🧵 백그라운드 워커 스레드의 COM 다중 스레드 아파트먼트 초기화
- WIC나 셸 API를 백그라운드 스레드에서 사용할 때 반드시 시작 시 `CoInitializeEx(NULL, COINIT_MULTITHREADED)`를, 종료 시 `CoUninitialize()`를 쌍으로 호출할 것.

### 📜 PowerShell UTF-8 인코딩 및 C++ IO 원칙
- PowerShell 스크립트 작성 시 `-Encoding UTF8` 명시.
- C++ 파일 I/O 시 `std::wofstream` 대신 `WideCharToMultiByte(CP_UTF8, ...)` 후 `std::ofstream(..., ios::binary)` 사용.
- `#define NOMINMAX`를 Windows 헤더 인클루드 전에 반드시 선언.

---

# 2. EasyPic 프로젝트 특화 실수 및 개발 규칙 (Project-Specific Traps)

본 프로젝트(초고속 이미지 뷰어, WIC 하드웨어 가속/고속 디코딩, 파일 연결, 메타데이터/태그 관리, 고속 프리페칭) 특성상 준수해야 할 필수 규칙입니다.

### ⚡ 초고속 이미지 로딩 파이프라인 (Zero-Latency WIC & 비동기 프리페칭)
- **WIC(Windows Imaging Component) 엔진 채택**:
  - GDI+ 대비 3~10배 이상 빠르고 Windows OS에 기본 내장된 고성능 `WICImagingFactory`를 사용.
  - `IWICBitmapDecoder` 생성 시 `WICDecodeMetadataCacheOnDemand` 플래그를 사용하여 전체 픽셀 데이터를 미리 풀지 않고 디코딩 지연 시간을 최소화할 것.
- **양방향 백그라운드 프리페칭(Pre-fetching) 캐시**:
  - 현재 보고 있는 이미지($N$) 기준 앞뒤 이미지($N-1$, $N+1$)를 백그라운드 워커 스레드에서 미리 RAM에 비트맵으로 디코딩해둘 것.
  - 사용자가 좌우 화살표/마우스 휠을 넘길 때 디스크 I/O 없이 **0.001초(0ms 체감)로 즉각 화면 전환**.
- **메모리 캐시 관리 (LRU Cache)**:
  - 무제한 메모리 점유를 방지하기 위해 최대 캐시 개수(예: 5~10장) 또는 용량(예: 512MB) 초과 시 가장 오래된 비트맵을 즉시 해제하여 메모리 누수를 원천 방지할 것.

### 🔗 Windows 11 파일 확장자 연결 및 UserChoice 맹점 방지 원칙
- **원인 및 실수 방지**: Windows 11은 `UserChoice` 해시 보호가 적용되므로 단순 HKCU 기본값 변경만으로는 기본 앱 지정이 불가능함.
- **방지 원칙**:
  1. ProgID는 `EasyPic.Image`로 일원화하고, `HKCU\Software\Classes\EasyPic.Image\shell\open\command`에 `"<exePath>" "%1"` 등록.
  2. `HKCU\Software\Classes\Applications\EasyPic.exe\SupportedTypes`에 지원 이미지 확장자(`.jpg`, `.jpeg`, `.png`, `.gif`, `.bmp`, `.webp`, `.ico`, `.tiff`, `.tif`, `.tga` 등) 100% 등록.
  3. `HKCU\Software\EasyPic\Capabilities\FileAssociations` 및 `HKCU\Software\RegisteredApplications`에 정식 등재.
  4. 구형 API 대신 Windows 11 공식 딥링크 `ms-settings:defaultapps?registeredAppUser=EasyPic` (fallback: `ms-settings:defaultapps`)을 호출하여 즉시 기본 앱 변경 화면으로 연결.
  5. `HKCU\Software\Microsoft\Windows\CurrentVersion\App Paths\EasyPic.exe`에 `(Default)=exePath`, `Path=exeDir` 필수 등록으로 탐색기 '신규 앱' 플라이아웃 경합 방지.

### 🏷️ 태그(EXIF 메타데이터) 읽기 및 안전 수정 원칙
- **WIC 메타데이터 쿼리 리더/라이터**:
  - `IWICMetadataQueryReader`를 통해 EXIF 태그(`System.Keywords`, `XPKeywords`, `ImageDescription`, `UserComment`, `DateTimeOriginal`, `CameraModel` 등)를 고속 파싱.
- **수정 시 원본 파일 안전 보장 (트랜잭션 저장)**:
  - 메타데이터 수정 시 원본 파일에 직접 덮어쓰다 중단되면 파일이 깨질 위험이 있음.
  - 반드시 임시 파일(`{원본}.tmp_<uuid>`)로 인코딩(`IWICBitmapEncoder` + `IWICMetadataQueryWriter`)한 뒤, 원본을 교체(`ReplaceFileW` 또는 `MoveFileExW`)하여 100% 원본 무결성을 유지할 것.
- **비파괴 태그 사이드카 Fallback**:
  - EXIF 저장을 지원하지 않는 포맷(또는 쓰기 금지된 파일)을 위해 동일 폴더의 `.easypic_tags.json` 또는 NTFS ADS(Alternate Data Streams) 형태의 로컬 태그 데이터베이스를 보조로 지원하여 어떤 이미지 포맷이든 태그 검색/추가가 가능하도록 구현할 것.

### 🧭 고속 네비게이션 및 정렬 일관성 원칙
- **자연어 정렬(Natural Sort)**:
  - 윈도우 탐색기와 동일한 순서(`img1.jpg`, `img2.jpg`, `img10.jpg`)로 탐색할 수 있도록 파일 목록 정렬 시 반드시 `StrCmpLogicalW`를 사용할 것.
- **단축키 및 마우스 매핑**:
  - 다음/이전: `Right Arrow`, `Left Arrow`, `PageDown`, `PageUp`, `Space` / `Backspace`
  - 확대/축소: `Ctrl + 마우스 휠` 또는 `+`, `-`
  - 마우스 휠 기본 동작: 환경설정에서 '다음/이전 파일' 또는 '확대/축소' 중 사용자 선택 가능하도록 지원.
  - 뷰 모드 토글: `1` (화면에 맞추기), `2` (원본 크기 100%), `3` (너비 맞춤), `4` (높이 맞춤), `F11` / 우클릭 메뉴 (전체화면), 더블클릭 (창 최대화/복원).

### 🖥️ 화면 크기 맞추기 및 뷰포트 스케일링 원칙
- 기본 모드는 **창/화면에 맞추기(Fit to Window)**:
  - 이미지가 창보다 클 경우(`m_fitZoom < 1.0f`): 가로/세로 비율(Aspect Ratio)을 엄격히 보존하여 여백 중앙(Letterbox/Pillarbox)에 자동 축소(`m_zoom = m_fitZoom`) 배치.
  - 이미지가 창보다 작을 경우(`m_fitZoom >= 1.0f`): 억지로 확대하여 도트/블러 픽셀 뭉개짐을 유발하지 않고, **100% 원본 1:1 크기(`m_zoom = 1.0f`)로 중앙 배치** (`m_zoom = std::min(1.0f, m_fitZoom)`).
- **전체화면(Fullscreen, F11)** 진입 시 윈도우 스타일(`WS_POPUP`) 전환 및 테두리/타이틀바 완전 제거, 모니터 작업 영역 전체(`GetMonitorInfoW`)를 채우도록 처리.
- 줌 확대 시 마우스 커서 위치를 중심으로 확대(Cursor-centered Zoom)하여 부드러운 확대 경험 제공.
- 이미지 패닝(Panning): 원본 이상 확대 상태에서 마우스 좌클릭 드래그로 자유롭게 이동.

### 🗑️ 파일 삭제 시 휴지통 이동(Undo 지원)
- 뷰어에서 `Del` 키 입력 시 즉시 영구 삭제하지 말고, `IFileOperation` 또는 `SHFileOperationW`(`FOF_ALLOWUNDO`)를 사용하여 윈도우 휴지통으로 안전하게 이동시키고 사용자 확인 다이얼로그를 제공할 것.

### 🖼️ WIC 블록 인터페이스 및 헤더 분리 맹점 방지 (`wincodecsdk.h`)
- **실제 실수**: WIC 메타데이터 직접 수정 및 스트림 커밋 시 `IWICMetadataBlockWriter`와 `IWICMetadataBlockReader`를 사용하려 했으나 `wincodec.h`만 인클루드하여 `C2065: 선언되지 않은 식별자입니다` 컴파일 실패 발생.
- **방지 원칙**: WIC 저수준 블록 입출력 인터페이스는 표준 `wincodec.h`가 아니라 별도의 SDK 헤더인 **`<wincodecsdk.h>`**에 정의되어 있으므로, 메타데이터 블록 조작 시 반드시 두 헤더를 함께 인클루드할 것.

### 📜 Windows 리소스 컴파일러(rc.exe) 인코딩(CP949) 및 큰따옴표 닫힘 검증 (`RC2104`)
- **실제 실수**: `.rc` 파일 생성 시 UTF-8 BOM 부재로 인해 한글 문자열 끝의 따옴표가 뭉개져 다음 라인의 키워드(`DEFPUSHBUTTON`)까지 문자열로 먹혀 `RC2104: undefined keyword or key name: ?` 에러 발생.
- **방지 원칙**:
  1. Windows `.rc` 파일은 반드시 한국어 표준 ANSI 인코딩인 **CP949**로 명시적으로 저장할 것.
  2. `.vcxproj`의 `<ResourceCompile>`에 `<Culture>0x0412</Culture>`와 `<AdditionalIncludeDirectories>$(ProjectDir)res;$(ProjectDir);%(AdditionalIncludeDirectories)</AdditionalIncludeDirectories>`를 필수로 등록할 것.
  3. 모든 버튼 및 정적 라벨의 캡션 큰따옴표(`"..."`) 열고 닫힘을 엄격히 검증할 것.

### 🎨 Win32 컨텍스트 메뉴 내 `hbmpItem` 우측 빈 흰색 아이콘 결함 및 네이티브 표준화 원칙
- **실제 실수**: 마우스 우클릭 팝업 메뉴에 그래픽 아이콘을 넣으려고 `MENUITEMINFO.hbmpItem`에 GDI 32비트 DIBSection 비트맵을 연결함. 그러나 Windows 10/11 시스템 메뉴 렌더러는 `hbmpItem`을 메뉴 텍스트 **오른쪽 끝**에 강제 배치하며, OS 테마(DWM/UxTheme)의 알파 채널 파싱 특성상 비트맵이 흉측한 **"빈 흰색 네모 상자"**로 깨져 나타나 사용자에게 큰 불쾌감을 줌.
- **방지 원칙**:
  1. Win32 기본 팝업 메뉴(`CreatePopupMenu`)에서는 불안정하고 오른쪽에 깨져 붙는 `hbmpItem`이나 복잡한 비트맵 코드를 억지로 쓰지 말 것.
  2. Windows 11 네이티브 테마와 완벽히 일치하는 단정한 텍스트 및 탭(`\t`) 정렬 단축키 구조로 구성할 때 가장 높은 시인성과 깔끔한 UX를 제공함.

### 🔗 Windows 탐색기 셸 컨텍스트 메뉴(`SystemFileAssociations\image\shell`) 필수 등록 원칙
- **실제 실수**: 파일 확장자 연결 시 `OpenWithProgids`와 `Capabilities`만 등록해두어, 사용자의 PC에서 다른 프로그램(KingView, 포토스케이프 등)이 기본 앱으로 잡혀 있는 경우 탐색기에서 그림 파일을 우클릭해도 EasyPic 메뉴가 전혀 나타나지 않아 "그림 파일 우클릭해도 안 나온다"는 치명적 불만 초래.
- **방지 원칙**:
  1. Windows 11 `UserChoice`로 인해 기본 앱 지정이 즉시 안 되더라도, 탐색기에서 어떤 이미지 파일이든 마우스 우클릭 시 최상위 메뉴에 **"EasyPic으로 보기" (프로그램 아이콘 포함)**가 100% 즉시 나타나도록 아래 레지스트리를 필수로 등록할 것:
     - `HKCU\Software\Classes\SystemFileAssociations\image\shell\EasyPic`
       - `(Default)`: `"EasyPic으로 보기"`
       - `Icon`: `"<exePath>"`
       - `command`: `"<exePath>" "%1"`
  2. `PerceivedType=image`가 지정되지 않은 특수/RAW 포맷(.psd, .tga, .dds, .cr2 등)을 대비해 36종 전체 지원 확장자의 `SystemFileAssociations\<ext>\shell\EasyPic` 및 `<ext>\shell\EasyPic`에도 일괄 등록할 것.
  3. 프로그램 시작 시(`main.cpp`) 및 확장자 연결 적용 시 즉시 등록을 수행하고 `SHChangeNotify(SHCNE_ASSOCCHANGED, SHCNF_IDLIST, nullptr, nullptr)`를 호출하여 재부팅/탐색기 재시작 없이 즉시 우클릭 메뉴가 뜨도록 완결할 것.

### 🚫 동영상/미디어 파일 탐색 시 UI 프리징(멈춤) 원천 차단 원칙
- **실제 실수**: 폴더 내 이미지들을 탐색할 때 중간에 `.mp4`, `.avi`, `.mkv` 등 동영상 파일이 섞여 있거나 인자로 넘어왔을 때, 확장자 검증 없이 WIC의 `CreateDecoderFromFilename`에 그대로 넘김. Windows WIC 엔진이 내부적으로 DirectShow/Media Foundation 필터를 탐색하느라 **UI 스레드가 수십 초간 블로킹되어 멈춰버리는(Freezing)** 치명적 결함 발생.
- **방지 원칙**:
  1. `IsMediaOrVideoExtension` 동영상/오디오 확장자 블랙리스트 가드를 0ms에 발동하여 WIC 호출 자체를 원천 차단(`return nullptr;`)할 것.
  2. 폴더 순회(`ScanDirectory`) 시 동영상 파일은 즉시 스킵(`continue`)하고, 순수 이미지 파일만 목록에 수집할 것.
  3. 만약 사용자가 동영상 파일을 직접 열었을 경우에도 멈추지 않고 동일 폴더 내의 가장 가까운 **'첫 번째 유효한 이미지'로 0초 만에 스마트 전환**하도록 방어할 것.

### 🧩 30종 이상 확장 포맷 지원 및 자체 디코더(Custom Decoder) 통합 원칙
- **개발 패턴 요약**:
  - WIC 표준 코덱에 의존하지 않고, 그래픽/게임 디자이너가 필수적으로 사용하는 **TGA, PSD, HDR, DDS, PCX, PNM(PPM/PGM/PBM)** 포맷을 순수 C++ 고속 네이티브 파서(`CustomImageDecoders`)로 직접 구현.
  - 단일 실행 파일만으로 외부 코덱 설치 없이도 모든 이미지 포맷을 즉각 0ms 디코딩하여 32bpp BGRA DIBSection으로 통합 렌더링할 것.

### 🛑 WIC FlipRotator의 대용량 EXIF JPEG 무한 블로킹(Hang) 및 순수 RAM 회전 원칙
- **실제 실수**: 갤럭시/아이폰 등 스마트폰으로 촬영한 세로 사진(`Orientation = 6` 또는 `8`)을 디코딩할 때, WIC의 `IWICBitmapFlipRotator`를 JPEG 디코더 프레임 스트림에 직접 물려 `CopyPixels`를 호출함. 고해상도(4000×3000 등) 사진에서 WIC 엔진 내부가 90도 스캔라인 랜덤 변환을 수행하다 데드락에 빠져 **프로그램이 무한 대기(Hang) 상태로 완전히 뻗어버리는 치명적 결함** 발생.
- **방지 원칙**:
  1. WIC 레벨에서는 절대 불안정한 `IWICBitmapFlipRotator`를 사용하지 말고, 원본 픽셀 그대로 32bpp DIBSection으로 초고속 순차 디코딩할 것.
  2. 회전은 순수 C++ RAM 메모리 전치 함수(`ApplyOrientationDirect`)를 통해 비트맵 픽셀 버퍼를 직접 회전시킬 것. 이 방식은 OS 코덱 버그를 100% 회피하며 1200만 화소 고화질 사진도 **단 0.005초(5ms)** 만에 안전하게 회전을 완료함.
  3. 백그라운드 프리페칭 스레드와 메인 UI 스레드가 WIC 컴포넌트를 동시에 호출하여 데드락이 걸리지 않도록 `m_decodeLock` 뮤텍스로 완벽히 직렬화(Serialization)할 것.

### 📋 확장자 연결 관리 UI: 산만한 체크박스 나열 금지 및 ListView Checkbox 표준화
- **실제 안일한 태도**: 지원 확장자가 36종 이상으로 대폭 늘어났음에도 환경설정 대화상자에 7개의 개별 체크박스(`IDC_CHK_EXT_JPG` 등)만 하드코딩으로 어지럽게 나열하여, UI가 극도로 산만해지고 신규 포맷이 누락되는 부실한 상태를 방치함.
- **방지 원칙**:
  1. 지원 확장자가 5개를 초과하는 경우 개별 체크박스를 일절 배치하지 말고, 반드시 **`SysListView32` 리포트 뷰 + `LVS_EX_CHECKBOXES`**를 채택할 것.
  2. 컬럼을 `[확장자, 파일 형식 설명, 연결 상태]`로 구조화하여 수십 종의 포맷을 깔끔하게 스크롤 탐색할 수 있도록 구현할 것.
  3. `전체 선택`, `전체 해제`, `선택 확장자 연결 적용` 일괄 처리 버튼을 완비하여 사용자 편의성을 극대화할 것.

### 🔄 EXIF 촬영 방향 자동 회전 선택 옵션 및 실시간 캐시 무효화 원칙
- **개발 패턴 요약**:
  - 스마트폰(Galaxy, iPhone)의 촬영 방향(EXIF Orientation) 자동 보정 기능을 강제하지 않고, 사용자가 환경설정에서 ON/OFF를 자유롭게 선택할 수 있도록 `AppConfig.autoRotateExif` 및 레지스트리(`AutoRotateExif`)에 연동.
  - 설정 변경 시 `ImageEngine::SetAutoRotate`와 `ImageEngine::ClearCache()`를 연계 호출하여 RAM 디코딩 캐시를 즉시 비우고 현재 이미지(`LoadCurrentFile()`)를 다시 로드함으로써, 프로그램 재시작 없이 0초 만에 회전 반영/미반영이 즉시 전환되도록 처리할 것.

### 🖥️ 윈도우 창 상태 분리 원칙: 단독 실행 일반 창 및 파일 연결 시 최대화, 더블클릭 오동작 차단
- **개발 패턴 요약**:
  - 프로그램 단독 실행(`main.cpp` 인자 부재) 시에는 모니터 전체를 채우지 않고 깔끔한 기본 일반 창 크기(`SW_SHOWNORMAL`)로 기동.
  - 탐색기 파일 연결 또는 인자 전달로 이미지를 직접 열었을 때(`openTarget` 유효)만 즉시 넓은 시야의 **창 최대화(`SW_MAXIMIZE`)**로 실행.
  - 마우스 더블클릭(`WM_LBUTTONDBLCLK`) 시 창이 제멋대로 최대화/복원되는 동작을 전면 배제하여, 화면 하단 네비게이션 버튼이나 화면 조작 시 오동작과 당혹감을 원천 방지함.

### 🏷️ EXIF 날짜 문자열 표준 포맷팅(YYYY-MM-DD HH:MM:SS) 및 다중 쿼리 Fallback 원칙
- **개발 패턴 요약**:
  - 카메라 제조사(Samsung Galaxy, Apple iPhone 등)의 EXIF 원본 날짜는 콜론 구분자(`2026:06:26 21:19:02`)로 기록되어 있으므로, 사용자 UI(HUD 및 대화상자)에는 표준 날짜 형식인 **`YYYY-MM-DD HH:MM:SS`**로 자동 변환하여 표시.
  - 메타데이터 저장 시에는 다시 EXIF 표준 포맷(`YYYY:MM:DD HH:MM:SS`)으로 치환하여 파일 규격 무결성 보장.
  - WIC 메타데이터 쿼리 시 파일 형식이나 인코더에 따른 경로 차이를 완벽히 극복하기 위해 `/app1/ifd/exif/...`와 `/ifd/exif/...`, `/app1/ifd/...`와 `/ifd/...` 다중 fallback을 체계적으로 질의하여 정보 누락을 원천 차단.

### 🪟 모달리스(Modeless) 메타데이터 대화상자 및 실시간 양방향 동기화 원칙
- **개발 패턴 요약**:
  - EXIF 대화상자를 블로킹 방식의 모달(`DialogBox`) 대신 **모달리스(`CreateDialogParamW`)**로 생성하여 사용자가 메인 뷰어 창과 동시에 조작 가능하도록 설계.
  - 뷰어에서 좌우 화살표, 마우스 휠, 하단 바 버튼 등으로 사진을 넘기면 메타데이터 창의 `UpdatePath`를 즉시 호출하여 실시간 자동 갱신.
  - 메타데이터 대화상자 내부에도 `[ ◀ 이전 ]`, `[ 다음 ▶ ]` 네비게이션 버튼을 완비하고 메인 윈도우에 `WM_COMMAND(IDM_PREV_IMAGE/IDM_NEXT_IMAGE)`를 포워딩하여 완벽한 양방향 동기화 구현.

### 🕹️ 감응형 플로팅 네비게이션(Hover Navigation) 및 Tab 상세 HUD 박스 패턴
- **개발 패턴 요약**:
  - 화면 최상단 전체를 가로막던 구형 정보 바를 완전 철거하고, 좌측 상단에 세련된 반투명 다크 라운드 HUD 박스로 파일 정보 표시 (단축키 `O` 또는 환경설정에서 토글).
  - `Tab` 키 입력 시 좌측 상단 HUD에 기종명, 촬영 일시, 조리개, 노출시간, ISO 감도, 초점거리 등 상세 EXIF 정보를 펼침 토글.
  - 마우스가 화면 하단(75px 이내)에 진입할 때만 마우스 감응(`WM_MOUSEMOVE` + `TrackMouseEvent`)으로 알파 블렌딩 플로팅 네비게이션 바(`[ ◀ 이전 ]  [ 1 / 625 ]  [ 다음 ▶ ]`)를 띄워 몰입도 높은 뷰잉 환경과 원클릭 이동 편의성을 동시에 달성.

### 🖼️ 탐색기 우클릭 메뉴 내 실시간 이미지 썸네일(사진 미리보기) 렌더링 원칙 (COM 셸 확장 DLL)
- **실제 실수**: 사용자가 "그림 파일 우클릭 시 그림을 보여주라"고 지시했을 때, 단순 정적 텍스트 메뉴("EasyPic으로 보기")만 추가하고 만족하는 치명적 안일함을 보임. 사용자의 실제 의도는 알씨(ALSee)/꿀뷰(Honeyview)처럼 탐색기 우클릭 팝업 메뉴 항목 **자체에 해당 이미지의 실제 썸네일(사진 비트맵)이 직접 시각적으로 뜨는 것**이었음.
- **방지 원칙**:
  1. 단순 레지스트리 텍스트 메뉴와 **탐색기 셸 컨텍스트 메뉴 썸네일 렌더러(`IShellExtInit`, `IContextMenu`)**의 요구사항 차이를 엄격히 구별할 것.
  2. 탐색기 프로세스(`explorer.exe`) 내에서 동적 비트맵을 메뉴에 띄우기 위해서는 반드시 64비트 COM InProcServer DLL(`EasyPicShell.dll`)을 빌드하고 `SystemFileAssociations\image\ShellEx\ContextMenuHandlers` 및 36종 확장자에 등록해야 함.
  3. DWM 투명 처리 버그를 방지하기 위해 32bpp DIBSection 생성 시 모든 픽셀의 알파 채널을 255(`0xFF`)로 명시적 보정할 것.
  4. 설치 프로그램(`EasyInstall`) 패키징 시 `EasyPicShell.dll`을 메인 바이너리와 함께 단일 번들링하여 원스톱 배포를 완결할 것.

### 🎴 셸 메뉴 썸네일: hbmpItem 한 줄 구김 맹점 및 IContextMenu3 오너드로우(Owner-Draw) 일체형 카드 렌더링 원칙
- **실제 실수**: 셸 확장 DLL을 구현하면서 단순히 `MENUITEMINFO.hbmpItem`에 비트맵을 연결함. 그러나 Windows 메뉴는 기본 텍스트 한 줄 높이에 맞춰 비트맵을 옆에 덧붙이므로 "메뉴에 결합된 게 아니고 그 위에 띄운 느낌, 겉도는 느낌, 높이도 한 줄 수준으로 구림"이라는 치명적 불만 초래.
- **방지 원칙**:
  1. 썸네일 메뉴 항목에는 절대 단독 `hbmpItem`을 쓰지 말고, 반드시 **`IContextMenu3`의 `MFT_OWNERDRAW`** 방식을 채택할 것.
  2. `WM_MEASUREITEM`에서 메뉴 항목 크기를 **너비 240px, 높이 150px (DPI 비례)**로 명시적으로 지정하여, 탐색기 메뉴 자체가 시원하고 큼직한 전용 프리뷰 사각형 공간을 확보하도록 강제할 것.
  3. `WM_DRAWITEM`에서 더블 버퍼링 메모리 DC를 통해:
     - 마우스 호버(선택) 상태에 따른 Windows 11 스타일 부드러운 라운드 하이라이트 배경
     - 상단 중앙 고화질 비율 유지 썸네일 + 단정한 1px 카드 테두리
     - 하단 파일명(Bold), 해상도(`4000 × 3000`), 용량(`3.2 MB`), 안내 문구를
     하나의 완성된 일체형 프리뷰 카드 위젯으로 정갈하게 렌더링할 것.

### ⚙️ EasyInstall 설치 빌더의 타 프로젝트 --register 누락 결함 및 EasyZip 표준 파이프라인 준수 원칙
- **실제 실수**: `easyinstall` 빌더의 소스 코드(`InstallerWizard.cpp`, `Uninstaller.cpp`)에서 `if (lowerMain == L"easyzip.exe")`로 하드코딩되어 있어, `EasyPicSetup.exe`를 설치했을 때 설치 시 `--register`와 삭제 시 `--unregister`가 전혀 실행되지 않아 셸 확장 DLL이 등록되지 않고 "설치해도 변한 게 없다"는 치명적 문제 발생.
- **방지 원칙**:
  1. `easyinstall` 설치 빌더는 특정 프로젝트명에 종속되지 않고, 메타데이터의 `mainExeName`에 대해 설치 시 `"<mainExe>" --register`, 삭제 시 `"<mainExe>" --unregister`를 100% 자동 실행하도록 범용화 파이프라인을 유지할 것.
  2. 모든 셸 확장을 사용하는 프로젝트는 `easyzip` 표준처럼 `FileAssociation.cpp`에 `RegisterShellExtensionDll(bool reg)`를 완비하여, `DllRegisterServer` / `DllUnregisterServer` 직접 호출과 레지스트리 보강을 일원화할 것.

### 🚫 탐색기 셸 확장 캐시 갱신 지연 및 탐색기 무재부팅 0초 즉시 반영 4대 원칙
- **실제 실수**: 사용자가 설치 또는 확장자 설정을 바꾼 후 "왜 탐색기를 껐다 켜야 적용되지?"라고 지적함. 단순 `SHChangeNotify(SHCNE_ASSOCCHANGED, SHCNF_IDLIST, nullptr, nullptr)`만 호출하면 탐색기 프로세스(`explorer.exe`)가 기존 셸 확장 핸들러 캐시를 그대로 유지하여 탐색기를 껐다 켜기 전까지 신규 DLL이 로드되지 않는 문제 발생.
- **방지 원칙**:
  1. **`SHCNF_FLUSHNOWAIT` 즉시 플러시**: `SHChangeNotify(SHCNE_ASSOCCHANGED, SHCNF_IDLIST | SHCNF_FLUSHNOWAIT, nullptr, nullptr)`를 호출하여 셸 변경 큐를 0초 만에 플러시할 것.
  2. **`WM_SETTINGCHANGE` 시스템 브로드캐스트**: `SendMessageTimeoutW(HWND_BROADCAST, WM_SETTINGCHANGE, 0, (LPARAM)L"Environment", SMTO_ABORTIFHUNG, 200, &dwResult)` 및 `(LPARAM)L"ShellState"`를 호출하여 열려 있는 모든 탐색기 창이 내부 셸 확장 목록을 즉각 다시 읽도록 강제할 것.
  3. **`Shell Extensions\Approved` 등록**: `HKCU\Software\Microsoft\Windows\CurrentVersion\Shell Extensions\Approved`에 CLSID를 등록하여 Windows 셸 보안 정책으로 인한 DLL 로드 지연/차단을 방지할 것.
  4. **범용 `*\ShellEx\ContextMenuHandlers\EasyPic` 등록**: `SystemFileAssociations` 인덱싱 지연 없이 어떤 이미지 파일이든 우클릭 즉시 0초 만에 셸 확장이 로드되도록 하고, DLL의 `Initialize`에서 비(非)이미지 파일은 0.0001초 만에 `E_FAIL`로 즉시 바이패스할 것.

### 🖼️ 셸 메뉴 썸네일: 텍스트 정보 전면 배제 및 순수 대형 사진(Full Frame) 렌더링 원칙
- **실제 실수**: 셸 메뉴 오너드로우 카드 하단에 파일명, 해상도, 파일 크기 등 텍스트 정보를 함께 그렸으나, 텍스트가 공간을 차지하여 정작 중요한 사진 크기가 축소되고 "이미지만 보여줘, 사진 정보는 다 지워.. 괜히 이미지만 작아지고 지저분하잖아"라는 사용자 불만 초래.
- **방지 원칙**:
  1. 컨텍스트 메뉴 썸네일 카드에서는 파일명이나 메타데이터 텍스트를 일절 그리지 말고, **전체 영역(240px × 150px)을 오직 순수한 고화질 썸네일 사진으로 꽉 채워서(가로 최대 228px, 세로 최대 138px, 비율 유지)** 중앙에 시원하게 렌더링할 것.
  2. 셸 확장 DLL이 유효하게 등록되었을 때는, 기존의 "EasyPic으로 보기" 일반 텍스트 메뉴(`\shell\EasyPic`)를 레지스트리에서 완전 삭제(`DeleteRegKeyRecursive`)하여 메뉴에 불필요한 중복 텍스트 항목이 뜨지 않고 오직 썸네일 카드만 나타나도록 일원화할 것.
  3. `RegDeleteTreeW` 호출 후 반드시 `RegDeleteKeyW`를 함께 호출하여 키 자체가 남지 않고 100% 완전 삭제되도록 할 것.

### 🚫 설치 완료 시 불필요한 메인 창 자동 실행 완전 차단 원칙
- **실제 실수**: 이미지 뷰어는 파일 연결이나 우클릭으로 열 때 주로 사용하는 유틸리티임에도, 설치 완료 시 메인 창이 자동 실행되어 휑한 빈 창이 떡하니 뜨는 사용자 불쾌감 유발 ("이 프로그램은 설치 완료되어도 프로그램창 띄우지마").
- **방지 원칙**:
  1. **설치 완료 시 메인 창 자동 실행 완전 차단**: 설치 프로그램 빌드 시 `--launch 0` 플래그를 정식 적용하고, 마법사 완료 페이지에서 `IDC_CHK_LAUNCH_NOW`를 기본 체크 해제/숨김 처리하여 설치 후 메인 창이 절대 뜨지 않고 설치 프로그램만 단독 종료되도록 완결할 것.

### 🚨 [대형 참사] 관리자(UAC) 프로세스에서 explorer.exe 임의 종료 및 작업표시줄 증발 영구 절대 금지
- **실제 치명적 실수**:
  - 탐색기 셸 확장을 즉시 로드하겠답시고, 관리자 권한(UAC High Integrity)으로 실행 중인 설치 프로그램(`InstallerWizard.cpp`)에서 `Shell_TrayWnd`에 종료 메시지를 보내 일반 사용자(Medium Integrity) 데스크톱 셸을 죽임.
  - 그 후 관리자 프로세스가 `ShellExecute("explorer.exe")`를 호출했으나, Windows UAC 보안 정책상 **관리자 권한 프로세스는 일반 사용자의 데스크톱 셸(작업표시줄)을 기동할 수 없어 프로세스가 그냥 침묵 종료(Silent Exit)**됨.
  - 결과적으로 **사용자의 바탕화면, 작업표시줄, 열려 있던 폴더가 모조리 사라지고 복구되지 않아 "설치시 explorer 꺼지고 다시 안 켜지네, 작업표시줄까지 없어져 그지같네"라는 극도의 분노와 치명적 사용성 파괴 참사**를 초래함.
- **방지 원칙 (영구 절대 철칙)**:
  1. **설치 프로그램이나 유틸리티가 사용자의 `explorer.exe`(작업표시줄/데스크톱)를 임의로 종료하거나 죽이는 행위는 절대, 영구히 금지함.**
  2. 설치 완료 및 설정 변경 시에는 오직 표준 시스템 알림(`SHChangeNotify(SHCNE_ASSOCCHANGED, SHCNF_IDLIST | SHCNF_FLUSHNOWAIT, ...)`, `WM_SETTINGCHANGE`)만 안전하게 전송하고, 탐색기 프로세스 자체는 절대로 건드리지 말 것.
  3. `explorer.exe`는 Medium 권한 세션 전용이므로, UAC 관리자 권한 프로세스에서 절대 `ShellExecute("explorer.exe")`를 호출하지 말 것.
  4. 만약 사용자가 수동으로 탐색기를 껐다 켤 때만 신규 셸 확장이 로드되는 OS 한계가 있더라도, 시스템을 파괴하는 강제 종료 꼼수를 쓰지 말고 정석적인 셸 브로드캐스트와 사용자 가이드로 완결할 것.

### 🚫 이미지 열기(더블클릭) 시 탐색기 2~3회 깜빡임 및 기동 지연 원천 차단 원칙
- **실제 실수**: `main.cpp` 진입점에서 이미지 파일을 열 때마다 `FileAssociation::RegisterCapabilities()`를 무심코 호출함. 이로 인해 이미지를 더블클릭할 때마다 매번 HKCU 레지스트리를 다시 쓰고 `SHCNE_ASSOCCHANGED` 및 `WM_SETTINGCHANGE` 시스템 브로드캐스트를 날려 윈도우 탐색기가 2~3번 깜빡거리고 뷰어 기동이 심각하게 지연되는 치명적 안일함 발생 ("그림파일 더블클릭으로 실행했더니 탐색기가 2~3번 깜빡이고 실행되네? 초고속 프로그램이 왜 이따구냐").
- **방지 원칙**:
  1. 이미지 열기 및 일반 실행 루틴에서는 **절대로 셸 알림(`SHChangeNotify`)이나 레지스트리 재등록 함수를 호출하지 말 것**.
  2. 오직 설치 시(`--register`)나 사용자가 환경설정에서 [적용] 버튼을 명시적으로 눌렀을 때만 1회 등록되도록 철저히 격리할 것.
  3. 더블클릭 시에는 0.0001초 만에 아무런 부가 작업 없이 즉각 비트맵을 디코딩하여 뷰어 창을 띄울 것.

### 🧩 셸 확장 썸네일 디코더의 비(非)WIC 포맷(PSD/TGA/HDR/DDS/PCX 등) 자체 디코더 연동 필수 원칙
- **실제 실수**: `EasyPicShell.dll`이 Windows 기본 WIC 코덱에만 의존하여, WIC가 지원하지 않는 포토샵(PSD)이나 그래픽/게임 포맷(TGA, HDR, DDS, PCX)의 우클릭 메뉴에 사진(썸네일)이 전혀 안 나오는 결함 방치 ("그리고 psd 파일은 마우스 오른쪽 메뉴에 그림이 안나오네").
- **방지 원칙**:
  1. 셸 확장 프로젝트(`EasyPicShell.vcxproj`)에도 메인 뷰어의 `CustomImageDecoders.cpp`를 필수로 링크할 것.
  2. WIC 미지원 포맷(PSD, TGA 등) 파일은 자체 파서로 0ms 32bpp DIB를 획득한 후 WIC 스케일러로 변환하여, 어떤 그래픽 포맷이든 탐색기 우클릭 메뉴에 대형 프리뷰 카드가 100% 정상 출력되도록 완결할 것.

### 🏁 투명 알파(PSD/PNG/TGA 등 누끼) 빈 공간 불일치(검정 vs 흰색) 버그 및 체커보드(Checkerboard) 표준 렌더링 원칙
- **실제 실수**:
  - 누끼 작업된 투명 이미지(예: 4채널 RGBA 포토샵 PSD 파일)를 열었을 때, 탐색기 우클릭 팝업 메뉴에서는 빈 공간이 **새까만 검은색**으로 나오고, 직접 메인 뷰어로 열면 **흰색**으로 나와 "빈 공간 맞는 거야? 빈 공간 배경 패턴을 표시하던가 해줘.. 두 이미지 동일하게"라는 사용자 불만 초래.
  - 원인:
    1. PSD의 투명 배경은 픽셀 색상이 `(0, 0, 0)` 또는 `(255, 255, 255)`이고 알파가 0임.
    2. 셸 확장 DLL(`EasyPicShell.cpp`)은 썸네일을 만들면서 Pre-multiplied 스케일링(`RGB * 0 = 0`) 후 DWM 버그 방지를 위해 알파 채널만 무심코 `0xFF`로 덮어써서 빈 공간이 **검은색(0, 0, 0)**으로 왜곡됨.
    3. 메인 뷰어(`MainWindow.cpp`)는 GDI `StretchBlt`로 알파를 무시하고 그려서 원본 버퍼의 흰색(255)이 그대로 노출됨.
- **방지 원칙**:
  1. **알파 채널 유무 정확 판별 (`CheckAlpha`)**:
     - 디코딩된 비트맵 픽셀을 순회하여 `a < 255`이면서 `a > 0`인 픽셀이 존재하는지 검사하여 실제 투명 알파 채널을 보유했는지 0ms에 정확히 판별(`curFrame.hasAlpha = true`).
     - 만약 모든 픽셀의 알파가 0인 구형/오류 포맷은 전체 알파를 255로 복구하고 `hasAlpha = false`로 안전하게 방어.
  2. **표준 8×8 화이트/연회색 체커보드 패턴 (`GetCheckerboardBrush`)**:
     - 그래픽 편집기(Photoshop, Paint.NET) 및 고성능 뷰어(Honeyview) 표준인 8×8 화이트(`RGB(255, 255, 255)`)와 연회색(`RGB(228, 228, 228)`) 격자 브러시를 메모리에 캐싱.
  3. **메인 뷰어: 체커보드 배경 + GdiAlphaBlend 결합**:
     - `hasAlpha`가 true인 경우 이미지 영역에 체커보드를 먼저 깔고, `GdiAlphaBlend`(`AC_SRC_OVER`, `AC_SRC_ALPHA`)로 Pre-multiplied Alpha 블렌딩 렌더링.
     - 패닝 시 브러시 원점(`SetBrushOrgEx`)을 이미지 오프셋에 일치시켜 매끄러운 뷰잉 경험 제공.
  4. **셸 확장 썸네일: 8×8 체커보드 위 Pre-multiplied 알파 합성**:
     - 썸네일 생성 시 투명 픽셀(`a < 255`)에 대해 8×8 체커보드 색상(`bg = (((x/8) + (y/8)) % 2 == 0) ? 255 : 228`)과 Pre-multiplied Alpha 합성: `pPixel[c] = pPixel[c] + (bg * (255 - a)) / 255`.
     - 최종 픽셀을 불투명(`0xFF`)으로 마감하여 탐색기 DWM/테마 메뉴에서도 빈 상자 깨짐 없이 100% 매끄럽게 렌더링.
     - 메인 뷰어와 탐색기 우클릭 썸네일 양쪽 모두 완전히 동일한 체커보드 패턴으로 투명 배경이 일치하도록 완결.

### 🚫 탐색기 기본 회전 메뉴 차단 및 Blocked 셸 확장 레지스트리 원칙
- **개발 패턴 요약**:
  - Windows 탐색기가 이미지 우클릭 시 임의로 띄우는 "오른쪽으로 회전", "왼쪽으로 회전" 메뉴를 제거하기 위해, `HKCU\Software\Microsoft\Windows\CurrentVersion\Shell Extensions\Blocked`에 Windows Photo Viewer Image Verbs CLSID인 `{FFE2A43C-56B9-4bf5-9A79-CC6D4285608A}`를 등록하여 시스템 셸 메뉴를 깔끔하게 정돈.
  - 프로그램 내부 뷰어의 회전 기능은 유지하면서, 종합적인 이미지 편집은 신규 '이미지 수정 및 일괄 변환' 창으로 일원화.

### 🎨 Windows 11/10 밝은 라이트 캡션바 및 다크 텍스트 테마 적용 원칙
- **개발 패턴 요약**:
  - 뷰어 내부가 다크 테마이더라도 제목바까지 검정색으로 칙칙해지는 것을 방지하기 위해 `DWMWA_USE_IMMERSIVE_DARK_MODE`를 FALSE로 설정.
  - Windows 11 `DWMWA_CAPTION_COLOR`(35)를 세련된 은은한 라이트 그레이(`RGB(242, 243, 245)`), `DWMWA_TEXT_COLOR`(36)를 다크 텍스트(`RGB(25, 25, 25)`)로 지정하여 OS 테마와 독립적인 밝고 산뜻한 타이틀바 구현.

### 🖼️ 반응형 최대화 이미지 일괄 수정기(Batch Editor) 및 실시간 미리보기 캔버스 원칙
- **개발 패턴 요약**:
  - 대량 이미지 변환 창은 사용자가 쾌적하게 작업할 수 있도록 진입 시 즉시 **창 최대화(`SW_MAXIMIZE`)**로 오픈.
  - 좌측(목록 관리 + 실시간 변환 미리보기 캔버스), 우측(크기/회전/포맷/저장위치/파일명 옵션 패널), 하단(프로그레스 바 + 원클릭 실행 버튼)의 반응형 동적 레이아웃(`WM_SIZE`) 완결.
  - 옵션 변경 시 선택된 이미지의 크기/회전/반전 결과를 0초 만에 메모리 비트맵으로 렌더링하여 실시간 미리보기(Live Preview) 제공.
  - 백그라운드 스레드에서 WIC Scaler/FlipRotator/Encoder를 활용하여 원본 무결성을 유지하며 초고속 일괄 처리 수행.

### 🚫 편집창 초기 목록 과잉 자동 추가 및 미리보기 비트맵 복사 결함 방지 원칙
- **실제 실수**:
  - 이미지 수정창을 띄울 때 해당 폴더의 모든 이미지를 임의로 자동 추가하여 사용자가 원치 않는 대량 파일이 리스트에 잡히는 불편 초래.
  - 미리보기 생성 시 불필요하게 `CopyImage(..., LR_CREATEDIBSECTION)`를 호출하다 실패하여 선택해도 미리보기가 전혀 뜨지 않고 빈 화면으로 남는 결함 발생.
  - 직접 해상도 입력 시 가로세로 비율 유지가 선택되어 있음에도 W/H가 독립적으로 동작하여 사용자가 일일이 계산해야 하는 불편 발생.
- **방지 원칙**:
  1. **초기 목록 단독 추가**: 편집창 오픈 시에는 반드시 '현재 보고 있던 해당 이미지 딱 1개'만 목록에 초기 등록하고, 다른 파일은 사용자가 `[+ 파일 추가...]`, `[+ 폴더 추가...]`나 **드래그 앤 드롭**으로 직접 선택하여 넣도록 할 것.
  2. **미리보기 비트맵 안전 렌더링**: `CopyImage`에 의존하지 말고 디코딩된 원본 비트맵을 직접 참조할 것. 알파가 없는 일반 이미지는 `StretchBlt`, 투명 이미지는 체커보드 + `GdiAlphaBlend`로 명확히 분기하여 100% 즉시 선명하게 표시할 것.
  3. **가로세로 비율 유지 양방향 실시간 동기화**: `가로세로 비율 유지`가 체크된 상태에서 가로(W) 수정 시 세로(H) = `round(W * origH / origW)`, 세로(H) 수정 시 가로(W) = `round(H * origW / origH)`로 자동 연동하고, 상호 재귀 호출을 방지하는 `m_isUpdatingAspect` 가드를 필수로 적용할 것.
  4. **특정 축(너비/높이/긴축/짧은축) 기준 리사이즈 옵션 완비**: 단순 긴 축 외에도 사용자가 원하는 특정 축(너비/높이 등)을 콤보박스로 선택하여 목표 픽셀 하나만 입력하면 나머지 축은 원본 비율에 맞춰 초고속 자동 리사이징되도록 지원할 것.

### 🖥️ 이미지 수정 변환창 2분할 대형 캔버스: 좌측하단(원본) vs 우측하단(변환예정) Side-by-Side 1:1 대조 레이아웃 원칙
- **실제 실수**:
  - 기존에는 좌측 패널 내에서 상단에 리스트뷰, 하단에 단일 미리보기를 배치함.
  - 이로 인해 미리보기 공간이 너무 좁아 원본 이미지가 콩알만 하게 작게 보이고, 원본과 변환 예정 결과물을 동시에 나란히 비교할 수 없는 답답함 초래 ("지금 원본이미지 크기 왜이리 작게 보이지, 이미지 수정 변환 창에 원본이미지를 좌측하단, 변환 예정 이미지는 우측하단에 표시되도록 수정해").
- **방지 원칙**:
  1. **상단 컨트롤 + 하단 대형 캔버스 2분할 레이아웃 구조**:
     - **상단 (높이 ~48%)**: 좌측(파일 추가/삭제 버튼 4개 + 이미지 목록 리스트뷰), 우측(크기/회전/포맷/저장위치/파일명 옵션 패널 5개 그룹).
     - **하단 (높이 ~45%)**: 창의 하단 전체를 가로 50:50으로 시원하게 분할:
       - **좌측 하단 `m_rcPreviewOrig`**: `[원본 이미지]` 전용 대형 캔버스 (원본 해상도 및 파일 용량 표시).
       - **우측 하단 `m_rcPreviewNew`**: `[변환 예정 미리보기]` 전용 대형 캔버스 (변환될 목표 해상도 및 포맷/품질 표시).
     - **최하단 바**: 프로그레스 바 + [선택한 1개만 저장/적용] + [전체 일괄 변환 시작] + [닫기].
  2. **개별 대형 썸네일 DIB 동적 생성 및 1:1 실시간 대조**:
     - 원본 캔버스와 변환 캔버스의 너비/높이에 맞춰 각각 종횡비를 유지하며 캔버스 영역에 꽉 차도록 최대 해상도로 32bpp DIBSection을 개별 생성.
     - 투명 채널이 있는 경우 표준 8×8 체커보드를 배경에 먼저 깔고 `GdiAlphaBlend`, 일반 이미지는 `StretchBlt`로 선명하게 렌더링.
     - 회전/반전 옵션 적용 시 우측 하단 캔버스에만 `PlgBlt` 변환을 즉각 반영하여 좌측 원본과의 시각적 차이를 0초 만에 직관적으로 비교 확인 가능하도록 완결.
  3. **원본 표시 크기 기준 상대 배율 동기화 및 굵은 외곽선 배제**:
     - 변환 이미지를 변환 캔버스에 무조건 꽉 채우면 축소/확대 비율이 시각적으로 체감되지 않으므로, 반드시 **화면에 표시된 원본 크기 스케일($S_{\text{orig}}$)을 동일하게 적용**하여 50% 축소 시 좌측 원본 표시 크기의 정확히 50% 크기로 렌더링할 것.
     - 썸네일 주위에 거슬리는 굵은 검은색 테두리(`FrameRect(..., BLACK_BRUSH)`)를 두르지 말고, 순수한 비트맵과 은은한 배경으로 깔끔하고 시원하게 마감할 것.

### 🧭 꿀뷰 스타일 상단 컨트롤 툴바 & 하단 탐색 트랙바(스크롤) 네비게이션 원칙
- **개발 패턴 요약**:
  1. **상단 플로팅 컨트롤 툴바 (`DrawTopToolbar`)**:
     - 마우스 커서가 창 상단(60px 이내)에 진입하면 세련된 반투명 다크 바(`RGB(24, 24, 24)`)가 부드럽게 노출됨.
     - **좌측 정보부**: `[ℹ️ 정보]` 토글 버튼 + 파일명, 해상도, 현재 줌(%), 파일 크기 표시.
     - **우측 뷰 모드 버튼군**: `[화면 맞춤]`, `[원본 100%]`, `[너비 맞춤]`, `[높이 맞춤]`, `[전체 화면]` 5종 버튼 배치.
     - 현재 활성화된 뷰 모드는 파란색 하이라이트(`RGB(45, 125, 230)`)로 상태를 직관적으로 표시하여 단축키나 우클릭 없이 상단에서 마우스 클릭 1회로 표시 방식을 즉시 전환.
  2. **하단 탐색 스크롤 트랙바 (`DrawBottomNavBar`)**:
     - `[◀ 이전]`과 `[다음 ▶]` 버튼 사이에 원형 드래그 썸(Thumb) 핸들이 포함된 **탐색 트랙바(Slider/Trackbar)**를 넓게 배치.
     - **원클릭 점프 탐색**: 트랙바의 임의 지점을 클릭하면 해당 위치의 사진 인덱스로 0초 만에 즉각 이동.
     - **실시간 드래그 스크롤**: 마우스 좌클릭 상태로 트랙바를 좌우로 드래그하면 수백~수천 장의 사진들 사이를 실시간 스크롤하며 고속 탐색.
     - 우측에 현재 위치 카운터(`[ 25 / 100 ]`)를 동기화하여 폴더 내 탐색 편의성을 극대화.
