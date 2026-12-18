<img src="icon.png" width="64" align="left" alt="">

# Haiku용 R InstallWizard

[English](README.md) · [日本語](README.ja.md)

터미널 없이 Haiku 패키지를 설치합니다. `.hpkg`를 창에 끌어다 놓거나 GitHub 주소를 입력한 뒤, 누구에게 설치할지 고르고 바탕화면에도 아이콘을 만들지 정하면 됩니다.

![바탕화면의 .hpkg를 R InstallWizard에 끌어다 놓는 장면](screenshots/drag.png)

![누구에게 설치할지 묻는 창](screenshots/ask.png)

![설치를 마치고 바탕화면에 아이콘이 생긴 모습](screenshots/done.png)

- **`.hpkg`를 끌어다 놓으면** 설치합니다. 모든 사용자(시스템)나 현재 사용자(홈) 중에서 고를 수 있습니다.
- **GitHub 주소를 입력하면**(`https://github.com/소유자/저장소`, 릴리스 페이지, 또는 `.hpkg` 직접 링크) 이 컴퓨터의 아키텍처에 맞는 패키지가 있는 가장 최근 릴리스를 내려받아 설치합니다.
  내려받는 중에 네트워크가 끊어져도 받은 부분은 남겨 둡니다. 몇 번은 저절로 다시 시도하고, 그래도 안 되면 다시 시도할지 묻고, 멈춘 곳부터 이어서 받습니다(서버가 이어 보내 주지 못하면 처음부터 받습니다). 다 받은 파일은 설치하기 전에 평소처럼 검사합니다.
- **프로그램이나 그 폴더를 끌어다 놓으면** 패키지를 만듭니다. 이름, 버전, 만든 사람, 소스 링크, 설치 위치(응용 프로그램, 환경설정, 명령줄)를 묻습니다. 소스 폴더도 함께 놓으면 `_source` 패키지도 만듭니다.

화면은 영어, 이탈리아어, 한국어, 일본어를 지원하며, Locale 환경설정의 언어 목록에서 이 중 가장 앞에 있는 언어를 씁니다.

## 안전 장치

pkgman에게 무엇이든 바꾸라고 하기 전에, R InstallWizard는 패키지의 이름, 버전, 아키텍처, 배포자, 필요한 패키지와 파일의 SHA-256, 출처를 보여 주고 다음을 확인합니다.

- **먼저 시스템.** 무엇이든 내려받거나 설치하기 전에, R AppMarket의 시스템 점검처럼 설치를 실패하게 만들 것들을 살펴보고 무엇이 문제이고 어떻게 하면 되는지 알려 줍니다. 패키지가 들어갈 볼륨의 빈 공간(pkgman의 계획이 나온 뒤에는 내려받을 것까지), `packages/administrative`에 끝나지 않은 패키지 변경이 남아 있는지(먼저 다시 시작), 다른 패키지 도구가 작업 중인지, `package_daemon`이 실행 중인지, 시계, 그리고 네트워크와 설정된 저장소와 다운로드 사이트가 응답하는지를 확인하며, 네트워크가 없는 경우, DNS 실패, 서버가 응답하지 않는 경우, 서버 오류를 구분합니다. 경고는 **그래도 설치**로 넘어갈 수 있고, 문제가 있으면 아무것도 바꾸기 전에 설치를 멈춥니다. 모두 괜찮으면 로그에 한 줄만 남깁니다.
- **서명된 저장소.** pkgman.rainygirl.com(패키지의 아키텍처에 맞는 저장소)에서 `SHA256SUMS`와 `SHA256SUMS.sig`를 내려받아 앱에 들어 있는 키로 Ed25519 서명을 확인합니다. 목록에 이 패키지(이름, 버전, 아키텍처)가 이 파일의 SHA-256과 함께 있으면, 누구에게서 받은 파일이든 **서명된 저장소와 일치**한다고 표시합니다. 서명 키의 SHA-256 지문(DER 형식 기준)은 다음과 같습니다.

  `1d8a1481ca875e514d02c9ee36f1e95c3dadaa82e7505eef8aaae8208ce2b323`

  첫 번째 키를 폐기할 때만 쓰는 예비 키도 받아들입니다.

  `6067a46eeae3cbeaed0d7dabbe75e1da342870f3f795d98b7f8c62fe76523c7a`

  직접 확인하려면 [verify-repo.sh](https://pkgman.rainygirl.com/verify-repo.sh)를 내려받아 `sh verify-repo.sh`를 실행하세요. 같은 지문이 출력됩니다.
- **릴리스의 체크섬.** GitHub에서는 `https://` 주소만 씁니다(일반 `http`로 넘기는 리디렉션은 거부합니다). 릴리스에 `<파일>.sha256`이나 `SHA256SUMS` 목록도 올라가 있으면 내려받은 파일을 그것과 대조하고, 맞지 않으면 아무것도 설치하지 않습니다.
- **그 밖의 파일**(다른 곳에서 받은 파일, 체크섬이 없는 릴리스)은 파일의 SHA-256과 함께 **서명된 출처가 아닙니다**라는 경고를 띄우고, 확인을 받은 뒤에만 설치합니다.
- **이 컴퓨터에서 돌아가는지, 공간은 충분한지.** 내려받기 전에, 파일 이름으로 본 아키텍처가 다른 패키지는 이유를 설명하고 내려받지 않으며, 같은 곳에 이 컴퓨터용 파일이 있으면 그것을 권합니다. 특정 시스템 빌드(`haiku == hrev...`, 하드웨어 드라이버가 그렇습니다)나 더 새로운·오래된 시스템을 요구하는 패키지는 어떤 빌드용으로 만들어졌고 이 시스템은 어떤 빌드인지 알려 주고, 설정된 저장소에 맞는 버전이 있으면 그것을 권합니다. 내려받을 파일과 설치될 패키지(packagefs는 `.hpkg`를 그대로 씁니다)가 여유분을 두고 각 볼륨에 들어가야 하며, 부족하면 필요한 양과 남은 양, 그리고 할 일(공간 확보, 다른 볼륨 사용 — 그것만으로 해결되면 다운로드는 마운트된 다른 볼륨으로 알아서 옮겨 갑니다 — 또는 볼륨 키우기)을 알려 줍니다.
- **설치된 버전.** 같은 버전이나 더 새로운 버전이 이미 설치되어 있으면 그렇게 알리고 pkgman을 실행하지 않습니다.
- **pkgman의 계획.** 설치는 먼저 실행하지 않은 채 pkgman에게 물어봅니다. 아무 저장소도 제공하지 않는 필요한 패키지는 목록으로 보여 줍니다. pkgman이 요청하지 않은 패키지를 제거하거나, 어떤 패키지의 버전을 내리거나, 시스템 패키지(`haiku`, `haiku_loader`, `haiku_x86`)를 건드리게 되면 R InstallWizard가 멈추고 그 변경 목록을 보여 줍니다. 계획을 세우다 pkgman이 비정상 종료하면 아무것도 변경하지 않았다고 알립니다.

## pkgman으로 설치

| Haiku | 명령 |
| --- | --- |
| 32비트 x86 (x86_gcc2) | `pkgman add-repo https://pkgman.rainygirl.com/x86_gcc2`<br>`pkgman install rinstallwizard_x86` |
| x86_64 | `pkgman add-repo https://pkgman.rainygirl.com/x86_64`<br>`pkgman install rinstallwizard` |
| arm64 | `pkgman install rinstallwizard` (RENKU 이미지에는 저장소가 이미 등록되어 있습니다) |

GitHub 릴리스마다 세 아키텍처의 `.hpkg`도 올라가 있어서, R InstallWizard에 `rainygirl/renkuos-rinstallwizard`를 입력해 자기 자신을 설치할 수도 있습니다.

설치한 뒤 Deskbar → Applications에서 **R InstallWizard**를 실행하십시오. Tracker에서 `.hpkg` 파일의 **Open with** 메뉴로도 열 수 있습니다.

또는 명령 한 줄로 설치할 수도 있습니다. 아키텍처에 맞는 저장소를 알아서 고릅니다([설명](https://github.com/rainygirl/renkuos-rappmarket/blob/main/README.ko.md)):

```sh
curl -fsSL https://raw.githubusercontent.com/rainygirl/renkuos-rappmarket/main/install.sh | sh -s -- rinstallwizard
```

## 소스에서 빌드

Haiku에서 `openssl3_devel`(32비트 시스템은 `openssl3_x86_devel`)을 설치한 뒤 빌드합니다.

```sh
make                # x86_64, arm64
setarch x86 make    # 32비트 x86_gcc2 시스템
```

다른 시스템에서 크로스 빌드하는 방법은 `tools/cross-build.sh`에, 패키지 만드는 방법은 `tools/make-hpkg.sh`에 있습니다. 안전 장치와 시스템 점검은 `tests/run-host-tests.sh`로 개발 컴퓨터에서 테스트합니다(OpenSSL 3과 curl이 필요합니다).

## 라이선스

MIT

## AI 사용 고지

R InstallWizard의 일부는 AI 코딩 도구(Anthropic Claude)의 도움을 받아 개발했습니다. 모든 코드는 작성자가 검토하고 테스트했습니다.
