#include "Strings.h"

#include <File.h>
#include <FindDirectory.h>
#include <Message.h>
#include <Path.h>

#include <stdlib.h>
#include <string.h>

#include <map>

namespace {

struct Translation {
	const char* en;
	const char* it;
	const char* ko;
	const char* ja;
};

// Korean is written in 합니다체; Japanese in です/ます.
const Translation kTranslations[] = {
	// Drop zone and main window
	{ "Working on it ...", "Al lavoro ...", "작업 중입니다 ...",
		"処理中です ..." },
	{ "Drop a package (.hpkg) here to install it,",
		"Trascina qui un pacchetto (.hpkg) per installarlo,",
		"패키지(.hpkg)를 여기에 끌어다 놓으면 설치하고,",
		"パッケージ (.hpkg) をここにドロップするとインストールし、" },
	{ "or a program or its folder to make a package.",
		"o un programma o la sua cartella per crearne un pacchetto.",
		"프로그램이나 그 폴더를 놓으면 패키지를 만듭니다.",
		"プログラムかそのフォルダーならパッケージを作ります。" },
	{ "Install", "Installa", "설치", "インストール" },
	{ "A repository (https://github.com/owner/name), one of its releases, "
		"or a link to an .hpkg file",
		"Un repository (https://github.com/proprietario/nome), una sua "
		"release o un link a un file .hpkg",
		"저장소 주소(https://github.com/소유자/이름), 그 릴리스, 또는 .hpkg "
		"파일 링크",
		"リポジトリ (https://github.com/所有者/名前)、そのリリース、または "
		".hpkg ファイルへのリンク" },
	{ "The newest release with a package for this computer is installed.",
		"Viene installata la release più recente con un pacchetto per "
		"questo computer.",
		"이 컴퓨터에 맞는 패키지가 있는 가장 최근 릴리스를 설치합니다.",
		"このコンピューター用のパッケージがある最新のリリースを"
		"インストールします。" },
	{ "Something is still being installed. Quit anyway?",
		"Un'installazione è ancora in corso. Uscire comunque?",
		"아직 설치하는 중입니다. 그래도 종료하시겠습니까?",
		"まだインストール中です。終了しますか?" },
	{ "Keep working", "Continua", "계속 진행", "続ける" },
	{ "Quit", "Esci", "종료", "終了" },
	{ "Busy with the last one; drop it again when this is done.",
		"Sto ancora lavorando; trascinalo di nuovo quando ho finito.",
		"앞의 작업을 처리하는 중입니다. 끝난 뒤 다시 끌어다 놓으십시오.",
		"前の作業を処理中です。終わってからもう一度ドロップしてください。" },
	{ "Only the packages are installed; the other items were left.",
		"Vengono installati solo i pacchetti; gli altri elementi sono "
		"stati ignorati.",
		"패키지만 설치하고 나머지 항목은 그대로 두었습니다.",
		"パッケージだけをインストールし、ほかの項目はそのままにしました。" },
	{ "Something else is being installed. Try again when it is done.",
		"È in corso un'altra installazione. Riprova quando sarà finita.",
		"다른 설치가 진행 중입니다. 끝난 뒤 다시 시도하십시오.",
		"別のインストールが進行中です。終わってからもう一度試してください。" },
	{ "OK", "OK", "확인", "OK" },
	{ "Installs Haiku packages: drop an .hpkg, or give a GitHub address.\n"
		"Drop a program instead and it makes the package for you.",
		"Installa pacchetti Haiku: trascina un .hpkg o indica un indirizzo "
		"GitHub.\nTrascina invece un programma e ne crea il pacchetto.",
		"Haiku 패키지를 설치합니다. .hpkg를 끌어다 놓거나 GitHub 주소를 "
		"입력하십시오.\n프로그램을 끌어다 놓으면 패키지를 만들어 줍니다.",
		"Haiku のパッケージをインストールします。.hpkg をドロップするか、"
		"GitHub のアドレスを入力してください。\nプログラムをドロップすると"
		"パッケージを作ります。" },

	// Installing
	{ "Install this?\n\n%1\nWho should get it?",
		"Installare?\n\n%1\nPer chi?",
		"설치하시겠습니까?\n\n%1\n누구에게 설치하시겠습니까?",
		"インストールしますか?\n\n%1\n誰にインストールしますか?" },
	{ "Cancel", "Annulla", "취소", "キャンセル" },
	{ "Only me", "Solo per me", "현재 사용자만", "自分だけ" },
	{ "Everyone", "Tutti", "모든 사용자", "すべてのユーザー" },
	{ "Cancelled.", "Annullato.", "취소했습니다.", "キャンセルしました。" },
	{ "%1 is already installed.", "%1 è già installato.",
		"%1은(는) 이미 설치되어 있습니다.", "%1 はすでにインストールされています。" },
	{ "Installing ...", "Installazione ...", "설치하는 중 ...",
		"インストール中 ..." },
	{ "Installed.", "Installato.", "설치했습니다.", "インストールしました。" },
	{ "Nothing in it to put on the Desktop.",
		"Niente da mettere sulla Scrivania.",
		"바탕화면에 놓을 항목이 없습니다.",
		"デスクトップに置ける項目はありません。" },
	{ "Installed.\n\nAdd an icon to the Desktop as well?\n\n%1",
		"Installato.\n\nAggiungere anche un'icona sulla Scrivania?\n\n%1",
		"설치했습니다.\n\n바탕화면에도 아이콘을 만드시겠습니까?\n\n%1",
		"インストールしました。\n\nデスクトップにもアイコンを作りますか?\n\n%1" },
	{ "No", "No", "아니요", "いいえ" },
	{ "Add to Desktop", "Aggiungi alla Scrivania", "바탕화면에 추가",
		"デスクトップに追加" },
	{ "%1 cannot be installed here.\n\n%2",
		"%1 non può essere installato qui.\n\n%2",
		"%1을(를) 이 컴퓨터에 설치할 수 없습니다.\n\n%2",
		"%1 はこのコンピューターにはインストールできません。\n\n%2" },
	{ "Looking up %1 ...", "Ricerca di %1 ...", "%1을(를) 찾는 중 ...",
		"%1 を検索中 ..." },
	{ "Asking GitHub ...", "Interrogo GitHub ...", "GitHub에 묻는 중 ...",
		"GitHub に問い合わせ中 ..." },
	{ "Found %1", "Trovato %1", "찾았습니다: %1", "見つかりました: %1" },
	{ "Downloading %1", "Download di %1", "%1 내려받는 중",
		"%1 をダウンロード中" },
	{ "Download failed: %1", "Download non riuscito: %1",
		"내려받지 못했습니다: %1", "ダウンロードに失敗しました: %1" },
	{ "Could not download %1.\n\n%2", "Impossibile scaricare %1.\n\n%2",
		"%1을(를) 내려받지 못했습니다.\n\n%2",
		"%1 をダウンロードできませんでした。\n\n%2" },
	// A download that lost its connection
	{ "%1 of %2", "%1 di %2", "%2 중 %1", "%2 中 %1" },
	{ "The connection was lost after %1: %2",
		"La connessione si è interrotta dopo %1: %2",
		"%1을(를) 받은 뒤 연결이 끊어졌습니다: %2",
		"%1 を受け取ったところで接続が切れました: %2" },
	{ "Connection lost. Trying again in %1 s ...",
		"Connessione persa. Nuovo tentativo tra %1 s ...",
		"연결이 끊어졌습니다. %1초 뒤 다시 시도합니다 ...",
		"接続が切れました。%1 秒後にもう一度試します ..." },
	{ "Trying again (%1 of %2) ...", "Nuovo tentativo (%1 di %2) ...",
		"다시 시도하는 중 (%2번 중 %1번째) ...",
		"もう一度試しています (%2 回中 %1 回目) ..." },
	{ "Trying again ...", "Nuovo tentativo ...", "다시 시도하는 중 ...",
		"もう一度試しています ..." },
	{ "Continuing from %1.", "Riprendo da %1.",
		"%1부터 이어서 받습니다.", "%1 から続きを受け取ります。" },
	{ "The server cannot continue where the download stopped, so it starts "
		"again from the beginning.",
		"Il server non può riprendere da dove il download si era fermato, "
		"quindi ricomincia dall'inizio.",
		"서버가 멈춘 곳부터 이어서 보내 주지 못하므로 처음부터 다시 "
		"받습니다.",
		"サーバーが止まったところから続きを送れないため、最初から"
		"受け取り直します。" },
	{ "Downloaded %1 after the connection came back; it is checked before "
		"it is installed.",
		"Scaricati %1 dopo il ritorno della connessione; il file viene "
		"verificato prima dell'installazione.",
		"연결이 돌아온 뒤 %1을(를) 모두 받았습니다. 설치하기 전에 "
		"검사합니다.",
		"接続が戻ってから %1 をすべて受け取りました。インストールする前に"
		"検査します。" },
	{ "The network connection was lost while downloading %1.",
		"La connessione di rete si è interrotta durante il download di %1.",
		"%1을(를) 내려받는 중에 네트워크 연결이 끊어졌습니다.",
		"%1 のダウンロード中にネットワーク接続が切れました。" },
	{ "%1 had arrived and is kept.",
		"Erano arrivati %1, che vengono conservati.",
		"%1까지 받았으며, 받은 부분은 그대로 보관합니다.",
		"%1 まで受け取りました。受け取った分はそのまま残してあります。" },
	{ "It was tried again %1 times without success.",
		"Sono stati fatti %1 nuovi tentativi, senza successo.",
		"자동으로 %1번 다시 시도했지만 연결되지 않았습니다.",
		"自動で %1 回試しましたが、接続できませんでした。" },
	{ "Check that this computer is on the network (the cable or Wi-Fi, "
		"Network preferences), then choose Retry.",
		"Controlla che questo computer sia in rete (cavo o Wi-Fi, "
		"preferenze Rete), poi scegli Riprova.",
		"이 컴퓨터가 네트워크에 연결되어 있는지(케이블이나 Wi-Fi, 네트워크 "
		"설정) 확인한 뒤 [다시 시도]를 누르십시오.",
		"このコンピューターがネットワークにつながっているか (ケーブルや "
		"Wi-Fi、ネットワーク設定) 確かめてから、「再試行」を押してください。" },
	{ "The download goes on from where it stopped.",
		"Il download riprende da dove si era fermato.",
		"내려받기는 멈춘 곳부터 이어서 진행합니다.",
		"ダウンロードは止まったところから続きます。" },
	{ "This server cannot continue a download, so it starts again from the "
		"beginning.",
		"Questo server non può riprendere un download, quindi ricomincia "
		"dall'inizio.",
		"이 서버는 내려받기를 이어서 보내 주지 못하므로 처음부터 다시 "
		"받습니다.",
		"このサーバーはダウンロードの続きを送れないため、最初から"
		"受け取り直します。" },
	{ "Details: %1", "Dettagli: %1", "자세한 내용: %1", "詳細: %1" },
	{ "Connection lost.", "Connessione persa.", "연결이 끊어졌습니다.",
		"接続が切れました。" },
	{ "Retry", "Riprova", "다시 시도", "再試行" },
	{ "The file has %1 bytes, not the %2 the release gives.",
		"Il file ha %1 byte, non i %2 indicati dalla release.",
		"파일 크기가 %1바이트로, 릴리스에 적힌 %2바이트와 다릅니다.",
		"ファイルは %1 バイトで、リリースに書かれた %2 バイトと違います。" },
	{ "Making a package of %1 ...", "Creazione del pacchetto di %1 ...",
		"%1의 패키지를 만드는 중 ...", "%1 のパッケージを作成中 ..." },
	{ "Making the package ...", "Creazione del pacchetto ...",
		"패키지를 만드는 중 ...", "パッケージを作成中 ..." },
	{ "Saved %1", "Salvato %1", "저장했습니다: %1", "保存しました: %1" },
	{ "Made in %1:\n\n%2", "Creato in %1:\n\n%2", "%1에 만들었습니다.\n\n%2",
		"%1 に作成しました。\n\n%2" },

	// Make-a-package window
	{ "Make a package", "Crea un pacchetto", "패키지 만들기",
		"パッケージの作成" },
	{ "Package \"%1\"", "Pacchetto \"%1\"", "\"%1\" 패키지",
		"パッケージ \"%1\"" },
	{ "Name:", "Nome:", "이름:", "名前:" },
	{ "Package name:", "Nome del pacchetto:", "패키지 이름:", "パッケージ名:" },
	{ "Version:", "Versione:", "버전:", "バージョン:" },
	{ "Summary:", "Descrizione:", "요약:", "概要:" },
	{ "Your name:", "Il tuo nome:", "만든 사람:", "作成者:" },
	{ "E-mail:", "E-mail:", "이메일:", "メール:" },
	{ "Source link:", "Link al sorgente:", "소스 링크:", "ソースのリンク:" },
	{ "Where the source code is, e.g. a GitHub repository",
		"Dove si trova il codice sorgente, ad es. un repository GitHub",
		"소스 코드가 있는 곳(예: GitHub 저장소)",
		"ソースコードの場所 (例: GitHub リポジトリ)" },
	{ "License:", "Licenza:", "라이선스:", "ライセンス:" },
	{ "Install as:", "Installa come:", "설치 형태:", "インストール形式:" },
	{ "Install for:", "Installa per:", "설치 대상:", "インストール先:" },
	{ "Application (in the Deskbar menu)",
		"Applicazione (nel menu della Deskbar)",
		"응용 프로그램 (Deskbar 메뉴)", "アプリケーション (Deskbar メニュー)" },
	{ "Preference (in the Preferences menu)",
		"Preferenza (nel menu Preferenze)", "환경설정 (Preferences 메뉴)",
		"設定 (Preferences メニュー)" },
	{ "Command-line tool", "Strumento da riga di comando", "명령줄 도구",
		"コマンドラインツール" },
	{ "Everyone (system)", "Tutti (sistema)", "모든 사용자 (시스템)",
		"すべてのユーザー (システム)" },
	{ "Only me (home)", "Solo per me (home)", "현재 사용자만 (홈)",
		"自分だけ (ホーム)" },
	{ "Choose" "\xE2\x80\xA6", "Scegli" "\xE2\x80\xA6", "선택" "\xE2\x80\xA6",
		"選択" "\xE2\x80\xA6" },
	{ "Remove", "Rimuovi", "제거", "削除" },
	{ "Save to:", "Salva in:", "저장 위치:", "保存先:" },
	{ "Make package", "Crea pacchetto", "패키지 만들기", "パッケージを作成" },
	{ "Make and install", "Crea e installa", "만들고 설치",
		"作成してインストール" },
	{ "Drop the source folder on this window to add it as a _source package.",
		"Trascina qui la cartella dei sorgenti per aggiungerla come "
		"pacchetto _source.",
		"소스 폴더를 이 창에 끌어다 놓으면 _source 패키지로 함께 만듭니다.",
		"ソースフォルダーをこのウィンドウにドロップすると _source "
		"パッケージとして追加します。" },
	{ "Source folder:", "Cartella sorgenti:", "소스 폴더:",
		"ソースフォルダー:" },
	{ "(none)", "(nessuna)", "(없음)", "(なし)" },
	{ "Choose the source folder", "Scegli la cartella dei sorgenti",
		"소스 폴더 선택", "ソースフォルダーを選択" },
	{ "Give the program a name.", "Dai un nome al programma.",
		"프로그램 이름을 입력하십시오.", "プログラムの名前を入力してください。" },
	{ "The package name may hold only small letters, digits and '_', and "
		"must start with a letter.",
		"Il nome del pacchetto può contenere solo lettere minuscole, cifre "
		"e '_', e deve iniziare con una lettera.",
		"패키지 이름에는 영문 소문자, 숫자, '_'만 쓸 수 있고, 영문자로 "
		"시작해야 합니다.",
		"パッケージ名には英小文字、数字、'_' だけが使え、英字で始める必要が"
		"あります。" },
	{ "The version may hold letters, digits, '.', '_' and '~' (like 1.0 or "
		"2.3.1), but no '-'.",
		"La versione può contenere lettere, cifre, '.', '_' e '~' (come 1.0 "
		"o 2.3.1), ma non '-'.",
		"버전에는 영문자, 숫자, '.', '_', '~'를 쓸 수 있고(예: 1.0, 2.3.1), "
		"'-'는 쓸 수 없습니다.",
		"バージョンには英字、数字、'.'、'_'、'~' が使えます (例: 1.0、"
		"2.3.1)。'-' は使えません。" },
	{ "Put your name in: a package says who made it.",
		"Inserisci il tuo nome: un pacchetto dice chi lo ha creato.",
		"이름을 입력하십시오. 패키지에는 만든 사람이 기록됩니다.",
		"名前を入力してください。パッケージには作成者が記録されます。" },
	{ "Cannot save into %1.", "Impossibile salvare in %1.",
		"%1에 저장할 수 없습니다.", "%1 に保存できません。" },

	// Package tools
	{ "This is a source package: it holds source code, not a program.",
		"Questo è un pacchetto sorgente: contiene codice, non un programma.",
		"소스 패키지입니다. 프로그램이 아니라 소스 코드가 들어 있습니다.",
		"ソースパッケージです。プログラムではなくソースコードが入って"
		"います。" },
	{ "This package is for %1, and this system is %2.",
		"Questo pacchetto è per %1, e questo sistema è %2.",
		"이 패키지는 %1용이고, 이 시스템은 %2입니다.",
		"このパッケージは %1 用で、このシステムは %2 です。" },
	{ "Desktop already has \"%1\"; left as it is.",
		"La Scrivania ha già \"%1\"; lasciato com'è.",
		"바탕화면에 이미 \"%1\"이(가) 있어 그대로 두었습니다.",
		"デスクトップにはすでに \"%1\" があるため、そのままにしました。" },
	{ "Added \"%1\" to the Desktop.", "Aggiunto \"%1\" alla Scrivania.",
		"바탕화면에 \"%1\"을(를) 추가했습니다.",
		"デスクトップに \"%1\" を追加しました。" },
	{ "%1 is not a package Haiku can read.",
		"%1 non è un pacchetto leggibile da Haiku.",
		"%1은(는) Haiku가 읽을 수 있는 패키지가 아닙니다.",
		"%1 は Haiku が読めるパッケージではありません。" },
	{ "%1 has no package name.", "%1 non ha un nome di pacchetto.",
		"%1에 패키지 이름이 없습니다.", "%1 にはパッケージ名がありません。" },
	{ "pkgman could not install it: %1",
		"pkgman non è riuscito a installarlo: %1",
		"pkgman이 설치하지 못했습니다: %1",
		"pkgman がインストールできませんでした: %1" },
	{ "There is no program in \"%1\": no file in it is marked executable.",
		"Non c'è alcun programma in \"%1\": nessun file è eseguibile.",
		"\"%1\"에 프로그램이 없습니다. 실행 파일로 표시된 파일이 없습니다.",
		"\"%1\" にはプログラムがありません。実行可能なファイルがありません。" },
	{ "Architecture: %1", "Architettura: %1", "아키텍처: %1",
		"アーキテクチャ: %1" },
	{ "Copying %1 ...", "Copia di %1 ...", "%1 복사하는 중 ...",
		"%1 をコピー中 ..." },
	{ "Could not copy \"%1\".", "Impossibile copiare \"%1\".",
		"\"%1\"을(를) 복사하지 못했습니다.", "\"%1\" をコピーできませんでした。" },
	{ "Could not make the Deskbar entry.",
		"Impossibile creare la voce della Deskbar.",
		"Deskbar 항목을 만들지 못했습니다.",
		"Deskbar の項目を作成できませんでした。" },
	{ "Could not write the package description.",
		"Impossibile scrivere la descrizione del pacchetto.",
		"패키지 정보를 쓰지 못했습니다.",
		"パッケージ情報を書き込めませんでした。" },
	{ "Creating %1 ...", "Creazione di %1 ...", "%1 만드는 중 ...",
		"%1 を作成中 ..." },
	{ "Copying the source folder ...", "Copia della cartella sorgenti ...",
		"소스 폴더를 복사하는 중 ...", "ソースフォルダーをコピー中 ..." },
	{ "Could not copy the source folder.",
		"Impossibile copiare la cartella sorgenti.",
		"소스 폴더를 복사하지 못했습니다.",
		"ソースフォルダーをコピーできませんでした。" },
	{ "Could not write the source package description.",
		"Impossibile scrivere la descrizione del pacchetto sorgente.",
		"소스 패키지 정보를 쓰지 못했습니다.",
		"ソースパッケージ情報を書き込めませんでした。" },
	{ "Making the package failed: %1",
		"Creazione del pacchetto non riuscita: %1",
		"패키지를 만들지 못했습니다: %1",
		"パッケージを作成できませんでした: %1" },

	// GitHub
	{ "GitHub sent something unreadable: %1",
		"GitHub ha inviato una risposta illeggibile: %1",
		"GitHub의 응답을 읽을 수 없습니다: %1",
		"GitHub の応答を読めません: %1" },
	{ "Type a GitHub address first.", "Scrivi prima un indirizzo GitHub.",
		"먼저 GitHub 주소를 입력하십시오.",
		"先に GitHub のアドレスを入力してください。" },
	{ "That is not a GitHub repository address. Use "
		"https://github.com/owner/repository, or a link to an .hpkg file.",
		"Non è l'indirizzo di un repository GitHub. Usa "
		"https://github.com/proprietario/repository o un link a un file "
		".hpkg.",
		"GitHub 저장소 주소가 아닙니다. https://github.com/소유자/저장소 "
		"형식이나 .hpkg 파일 링크를 입력하십시오.",
		"GitHub リポジトリのアドレスではありません。"
		"https://github.com/所有者/リポジトリ か .hpkg ファイルへのリンクを"
		"入力してください。" },
	{ "GitHub does not know %1.", "GitHub non conosce %1.",
		"GitHub에서 %1을(를) 찾을 수 없습니다.",
		"GitHub に %1 は見つかりません。" },
	{ "GitHub refused for now (%1). Try again in a while.",
		"GitHub per ora rifiuta (%1). Riprova tra un po'.",
		"GitHub가 지금은 요청을 거절했습니다(%1). 잠시 뒤 다시 "
		"시도하십시오.",
		"GitHub が現在リクエストを拒否しています (%1)。しばらくしてから"
		"試してください。" },
	{ "GitHub answered %1: %2", "GitHub ha risposto %1: %2",
		"GitHub 응답 %1: %2", "GitHub の応答 %1: %2" },
	{ "%1 has no releases on GitHub.", "%1 non ha release su GitHub.",
		"%1에는 GitHub 릴리스가 없습니다.",
		"%1 には GitHub のリリースがありません。" },
	{ "No release of %1 has a package (.hpkg) for %2.",
		"Nessuna release di %1 ha un pacchetto (.hpkg) per %2.",
		"%1의 어느 릴리스에도 %2용 패키지(.hpkg)가 없습니다.",
		"%1 のどのリリースにも %2 用のパッケージ (.hpkg) がありません。" },

	// Network
	{ "Cannot find %1 on the network.", "Impossibile trovare %1 in rete.",
		"네트워크에서 %1을(를) 찾을 수 없습니다.",
		"ネットワーク上で %1 が見つかりません。" },
	{ "Cannot connect to %1.", "Impossibile connettersi a %1.",
		"%1에 연결할 수 없습니다.", "%1 に接続できません。" },
	{ "The certificate of %1 is not trusted: %2. Is the system clock right?",
		"Il certificato di %1 non è attendibile: %2. L'orologio di sistema "
		"è corretto?",
		"%1의 인증서를 신뢰할 수 없습니다: %2. 시스템 시계가 맞는지 "
		"확인하십시오.",
		"%1 の証明書を信頼できません: %2。システムの時計は正しいですか?" },
	{ "The secure connection to %1 failed.",
		"La connessione sicura con %1 non è riuscita.",
		"%1과(와) 보안 연결을 맺지 못했습니다.",
		"%1 との安全な接続に失敗しました。" },
	{ "%1 did not answer properly.", "%1 non ha risposto correttamente.",
		"%1이(가) 제대로 응답하지 않았습니다.",
		"%1 から正しい応答がありませんでした。" },
	{ "The connection to %1 broke off.", "La connessione con %1 si è interrotta.",
		"%1과(와)의 연결이 끊어졌습니다.", "%1 との接続が切れました。" },
	{ "The server answered %1.", "Il server ha risposto %1.",
		"서버 응답: %1", "サーバーの応答: %1" },
	{ "Cannot write %1. Is the disk full?",
		"Impossibile scrivere %1. Il disco è pieno?",
		"%1에 쓸 수 없습니다. 디스크가 가득 찼는지 확인하십시오.",
		"%1 に書き込めません。ディスクがいっぱいではありませんか?" },
	{ "Too many redirects.", "Troppi reindirizzamenti.",
		"리디렉션이 너무 많습니다.", "リダイレクトが多すぎます。" },
	{ "%1 sent the download to an unencrypted (http) address, so it was "
		"not fetched.",
		"%1 ha rimandato il download a un indirizzo non cifrato (http), "
		"quindi non è stato scaricato.",
		"%1이(가) 다운로드를 암호화되지 않은(http) 주소로 보내서 받지 "
		"않았습니다.",
		"%1 がダウンロードを暗号化されていない (http) アドレスに転送したため、"
		"取得しませんでした。" },
	{ "Only https:// addresses are accepted: over plain http a download can "
		"be changed on the way.",
		"Sono accettati solo indirizzi https://: con il semplice http un "
		"download può essere modificato lungo il percorso.",
		"https:// 주소만 받습니다. 일반 http로는 다운로드가 도중에 바뀔 수 "
		"있습니다.",
		"https:// のアドレスだけを受け付けます。通常の http では、"
		"ダウンロードが途中で書き換えられるおそれがあります。" },

	// Where a package comes from, and whether anything vouches for it
	{ "Vendor: %1", "Fornitore: %1", "배포자: %1", "提供元: %1" },
	{ "Requires: %1", "Richiede: %1", "필요한 패키지: %1", "必要なもの: %1" },
	{ "From: %1", "Da: %1", "출처: %1", "入手元: %1" },
	{ "Made on this computer just now.",
		"Creato poco fa su questo computer.",
		"방금 이 컴퓨터에서 만들었습니다.",
		"このコンピューターで今作成したものです。" },
	{ "Checking the signed repository ...",
		"Verifica del repository firmato ...",
		"서명된 저장소를 확인하는 중입니다 ...",
		"署名付きリポジトリを確認しています ..." },
	{ "Matches the signed repository (%1).",
		"Corrisponde al repository firmato (%1).",
		"서명된 저장소(%1)의 파일과 일치합니다.",
		"署名付きリポジトリ (%1) のファイルと一致します。" },
	{ "(Signed with the backup key.)",
		"(Firmato con la chiave di riserva.)",
		"(예비 키로 서명되었습니다.)",
		"(予備の鍵で署名されています。)" },
	{ "Its signature does not check out.",
		"La sua firma non è valida.",
		"서명이 맞지 않습니다.",
		"署名が正しくありません。" },
	{ "Could not check the signed repository: %1",
		"Impossibile verificare il repository firmato: %1",
		"서명된 저장소를 확인할 수 없었습니다: %1",
		"署名付きリポジトリを確認できませんでした: %1" },
	{ "Checksum file: %1", "File di checksum: %1", "체크섬 파일: %1",
		"チェックサムファイル: %1" },
	{ "Could not download %1.", "Impossibile scaricare %1.",
		"%1을(를) 내려받을 수 없었습니다.",
		"%1 をダウンロードできませんでした。" },
	{ "Matches the checksum published with the release (%1).",
		"Corrisponde al checksum pubblicato con la release (%1).",
		"릴리스에 함께 게시된 체크섬(%1)과 일치합니다.",
		"リリースと一緒に公開されたチェックサム (%1) と一致します。" },
	{ "%1 does not match the checksum its release publishes, so it was not "
		"installed: it may have been changed or damaged on the way.\n\n"
		"The release says: %2\nThe download is: %3",
		"%1 non corrisponde al checksum pubblicato dalla sua release, quindi "
		"non è stato installato: potrebbe essere stato modificato o "
		"danneggiato lungo il percorso.\n\nLa release indica: %2\n"
		"Il download è: %3",
		"%1이(가) 릴리스에 게시된 체크섬과 맞지 않아 설치하지 않았습니다. "
		"도중에 바뀌었거나 손상되었을 수 있습니다.\n\n릴리스의 값: %2\n"
		"내려받은 파일: %3",
		"%1 はリリースが公開しているチェックサムと一致しないため、"
		"インストールしませんでした。途中で書き換えられたか、"
		"壊れた可能性があります。\n\nリリースの値: %2\n"
		"ダウンロードしたファイル: %3" },
	{ "Not from a signed source.", "Non proviene da una fonte firmata.",
		"서명된 출처에서 온 파일이 아닙니다.",
		"署名された入手元のものではありません。" },
	{ "%1 has no checksum for this file.",
		"%1 non ha un checksum per questo file.",
		"%1에 이 파일의 체크섬이 없습니다.",
		"%1 にはこのファイルのチェックサムがありません。" },
	{ "Not from a signed source", "Non proviene da una fonte firmata",
		"서명된 출처가 아닙니다", "署名された入手元ではありません" },
	{ "Neither the signed repository at pkgman.rainygirl.com nor a checksum "
		"published with it vouches for this file. Install it only if you "
		"trust where it came from.",
		"Né il repository firmato su pkgman.rainygirl.com né un checksum "
		"pubblicato insieme garantiscono per questo file. Installalo solo se "
		"ti fidi della sua provenienza.",
		"pkgman.rainygirl.com의 서명된 저장소도, 함께 게시된 체크섬도 이 "
		"파일을 보증하지 않습니다. 출처를 신뢰할 때에만 설치하십시오.",
		"pkgman.rainygirl.com の署名付きリポジトリも、一緒に公開された"
		"チェックサムも、このファイルを保証していません。入手元を信頼できる"
		"場合にだけインストールしてください。" },
	{ "Install anyway", "Installa comunque", "그래도 설치", "それでもインストール" },
	{ "Installing a package from an unsigned source, as confirmed.",
		"Installazione di un pacchetto da una fonte non firmata, come "
		"confermato.",
		"확인을 받았으므로 서명되지 않은 출처의 패키지를 설치합니다.",
		"確認を受けたので、署名されていない入手元のパッケージを"
		"インストールします。" },

	// What is installed, and pkgman's plan
	{ "only for you", "solo per te", "나만 사용", "自分だけ" },
	{ "for everyone", "per tutti", "모든 사용자", "全員" },
	{ "A newer version of %1 is already installed (%2), so this one (%3) "
		"was not installed. Nothing was changed.",
		"Una versione più recente di %1 è già installata (%2), quindi questa "
		"(%3) non è stata installata. Non è stato modificato nulla.",
		"%1의 더 새로운 버전(%2)이 이미 설치되어 있어 이 버전(%3)은 설치하지 "
		"않았습니다. 아무것도 변경하지 않았습니다.",
		"%1 のより新しいバージョン (%2) がすでにインストールされているため、"
		"このバージョン (%3) はインストールしませんでした。何も変更して"
		"いません。" },
	{ "It is already installed.\n\nAdd an icon to the Desktop as well?\n\n%1",
		"È già installato.\n\nAggiungere anche un'icona sulla Scrivania?\n\n%1",
		"이미 설치되어 있습니다.\n\n데스크톱에 아이콘도 추가하시겠습니까?\n\n%1",
		"すでにインストールされています。\n\nデスクトップにもアイコンを"
		"追加しますか?\n\n%1" },
	{ "Checking what pkgman would change ...",
		"Verifica delle modifiche che pkgman farebbe ...",
		"pkgman이 바꿀 내용을 확인하는 중입니다 ...",
		"pkgman が行う変更を確認しています ..." },
	{ "pkgman has nothing to do: it is already installed.",
		"pkgman non ha nulla da fare: è già installato.",
		"pkgman이 할 일이 없습니다. 이미 설치되어 있습니다.",
		"pkgman がすることはありません。すでにインストールされています。" },
	{ "R InstallWizard stopped this. Besides the package, pkgman would also "
		"make these changes, which can leave the system unable to start:\n\n"
		"%1\n\nNothing was changed.",
		"R InstallWizard ha fermato l'operazione. Oltre al pacchetto, pkgman "
		"farebbe anche queste modifiche, che possono impedire l'avvio del "
		"sistema:\n\n%1\n\nNon è stato modificato nulla.",
		"R InstallWizard가 작업을 중단했습니다. 이 패키지 외에도 pkgman이 다음 "
		"변경을 하게 되며, 이는 시스템이 시작되지 않게 만들 수 있습니다:\n\n"
		"%1\n\n아무것도 변경하지 않았습니다.",
		"R InstallWizard は処理を中止しました。このパッケージ以外に pkgman が"
		"次の変更も行うため、システムが起動しなくなるおそれがあります:\n\n"
		"%1\n\n何も変更していません。" },
	{ "pkgman would replace a newer installed version with this older one:"
		"\n\n%1\n\nNothing was changed.",
		"pkgman sostituirebbe una versione installata più recente con questa "
		"più vecchia:\n\n%1\n\nNon è stato modificato nulla.",
		"pkgman이 설치된 더 새로운 버전을 이 오래된 버전으로 바꾸게 됩니다:"
		"\n\n%1\n\n아무것도 변경하지 않았습니다.",
		"pkgman がインストール済みの新しいバージョンをこの古いバージョンで"
		"置き換えることになります:\n\n%1\n\n何も変更していません。" },
	{ "This package needs something that is not installed and that no "
		"repository offers:\n\n%1\n\nNothing was changed.",
		"Questo pacchetto richiede qualcosa che non è installato e che nessun "
		"repository offre:\n\n%1\n\nNon è stato modificato nulla.",
		"이 패키지에 필요한 것 중 설치되어 있지 않고 어느 저장소에도 없는 것이 "
		"있습니다:\n\n%1\n\n아무것도 변경하지 않았습니다.",
		"このパッケージには、インストールされておらず、どのリポジトリにも"
		"ないものが必要です:\n\n%1\n\n何も変更していません。" },
	{ "pkgman found problems with this package:\n\n%1\n\nNothing was changed.",
		"pkgman ha trovato problemi con questo pacchetto:\n\n%1\n\n"
		"Non è stato modificato nulla.",
		"pkgman이 이 패키지에서 문제를 발견했습니다:\n\n%1\n\n아무것도 "
		"변경하지 않았습니다.",
		"pkgman がこのパッケージに問題を見つけました:\n\n%1\n\n何も変更して"
		"いません。" },
	{ "pkgman crashed before it could work out the changes, so nothing was "
		"changed:\n\n%1",
		"pkgman si è interrotto in modo anomalo prima di calcolare le "
		"modifiche, quindi non è stato modificato nulla:\n\n%1",
		"pkgman이 변경 내용을 계산하기 전에 비정상 종료되어 아무것도 변경하지 "
		"않았습니다:\n\n%1",
		"pkgman が変更内容を決める前に異常終了したため、何も変更して"
		"いません:\n\n%1" },
	{ "pkgman could not work out the changes, so nothing was changed:\n\n%1",
		"pkgman non è riuscito a calcolare le modifiche, quindi non è stato "
		"modificato nulla:\n\n%1",
		"pkgman이 변경 내용을 계산하지 못해 아무것도 변경하지 않았습니다:\n\n%1",
		"pkgman が変更内容を決められなかったため、何も変更していません:"
		"\n\n%1" },
	// The system check before an install (SystemCheck.cpp)
	{ "Checking the system ...", "Controllo del sistema ...",
		"시스템을 점검하는 중입니다 ...", "システムをチェックしています ..." },
	{ "System check: no problems found.",
		"Controllo del sistema: nessun problema.",
		"시스템 점검: 문제가 없습니다.",
		"システムチェック: 問題はありません。" },
	{ "Problem: %1", "Problema: %1", "문제: %1", "問題: %1" },
	{ "Warning: %1", "Avviso: %1", "경고: %1", "警告: %1" },
	{ "Nothing was changed.", "Non è stato modificato nulla.",
		"아무것도 변경하지 않았습니다.", "何も変更していません。" },
	{ "The system check found a problem, so the install was not started:"
		"\n\n%1Nothing was changed.",
		"Il controllo del sistema ha trovato un problema, quindi "
		"l'installazione non è stata avviata:\n\n%1Non è stato modificato "
		"nulla.",
		"시스템 점검에서 문제를 발견해 설치를 시작하지 않았습니다:\n\n%1"
		"아무것도 변경하지 않았습니다.",
		"システムチェックで問題が見つかったため、インストールを始めません"
		"でした:\n\n%1何も変更していません。" },
	{ "The system check found something to look at first:\n\n%1"
		"Install anyway?",
		"Il controllo del sistema ha trovato qualcosa da verificare prima:"
		"\n\n%1Installare comunque?",
		"시스템 점검에서 먼저 살펴볼 것을 발견했습니다:\n\n%1그래도 "
		"설치하시겠습니까?",
		"システムチェックで先に確認したほうがよいことが見つかりました:\n\n"
		"%1それでもインストールしますか?" },
	{ "Going on despite the warnings, as confirmed.",
		"Si prosegue nonostante gli avvisi, come confermato.",
		"확인한 대로 경고를 무릅쓰고 계속합니다.",
		"確認のとおり、警告があっても続けます。" },
	{ "pkgman, which does the installing, is missing.",
		"Manca pkgman, che esegue l'installazione.",
		"설치를 맡는 pkgman이 없습니다.",
		"インストールを行う pkgman がありません。" },
	{ "It is part of the system (the haiku package). Restart; if it is still "
		"missing, the system needs repairing.",
		"Fa parte del sistema (il pacchetto haiku). Riavvia; se manca ancora, "
		"il sistema va riparato.",
		"시스템(haiku 패키지)의 일부입니다. 다시 시작하십시오. 그래도 없으면 "
		"시스템을 복구해야 합니다.",
		"システム (haiku パッケージ) の一部です。再起動してください。それでも"
		"ない場合はシステムの修復が必要です。" },
	{ "package_daemon is not running, so no package can be installed or "
		"removed now.",
		"package_daemon non è in esecuzione, quindi ora non si può installare "
		"né rimuovere alcun pacchetto.",
		"package_daemon이 실행되고 있지 않아 지금은 패키지를 설치하거나 제거할 "
		"수 없습니다.",
		"package_daemon が動いていないため、今はパッケージのインストールも"
		"削除もできません。" },
	{ "Restart the computer. If it is still not running afterwards, "
		"R AppMarket's System check shows why.",
		"Riavvia il computer. Se dopo non è ancora in esecuzione, il Controllo "
		"del sistema di R AppMarket mostra il perché.",
		"컴퓨터를 다시 시작하십시오. 그 뒤에도 실행되지 않으면 R AppMarket의 "
		"시스템 점검에서 원인을 볼 수 있습니다.",
		"コンピューターを再起動してください。それでも動かない場合は、"
		"R AppMarket のシステムチェックで原因がわかります。" },
	{ "Another package change is in progress (%1 is running).",
		"È in corso un'altra modifica ai pacchetti (%1 è in esecuzione).",
		"다른 패키지 변경이 진행 중입니다(%1 실행 중).",
		"別のパッケージ変更が進行中です (%1 が実行中)。" },
	{ "Wait until it has finished, then try again.",
		"Attendi che finisca, poi riprova.",
		"끝날 때까지 기다린 뒤 다시 시도하십시오.",
		"終わるまで待ってから、もう一度試してください。" },
	{ "An earlier package change was not finished: %1",
		"Una modifica ai pacchetti precedente non è stata completata: %1",
		"이전 패키지 변경이 끝나지 않았습니다: %1",
		"前のパッケージ変更が完了していません: %1" },
	{ "Restart the computer first: package_daemon completes or drops the "
		"change while starting up. Until then a new install fails or waits "
		"behind it.",
		"Prima riavvia il computer: all'avvio package_daemon completa o "
		"scarta la modifica. Fino ad allora una nuova installazione fallisce "
		"o resta in attesa.",
		"먼저 컴퓨터를 다시 시작하십시오. 시작하면서 package_daemon이 그 변경을 "
		"마치거나 버립니다. 그 전에는 새 설치가 실패하거나 뒤에서 기다리게 "
		"됩니다.",
		"先にコンピューターを再起動してください。起動時に package_daemon が"
		"その変更を完了するか破棄します。それまでは新しいインストールは失敗"
		"するか、後ろで待たされます。" },
	{ "A leftover of an interrupted install is still there: %1",
		"È rimasto un residuo di un'installazione interrotta: %1",
		"중단된 설치가 남긴 것이 아직 있습니다: %1",
		"中断したインストールの残りがまだあります: %1" },
	{ "It usually does no harm. R AppMarket's System check (renku-doctor "
		"--fix) can move it out of the way.",
		"Di solito non fa danni. Il Controllo del sistema di R AppMarket "
		"(renku-doctor --fix) può spostarlo da parte.",
		"대개 해가 없습니다. R AppMarket의 시스템 점검(renku-doctor --fix)으로 "
		"치워 둘 수 있습니다.",
		"通常は害はありません。R AppMarket のシステムチェック (renku-doctor "
		"--fix) で別の場所へ移せます。" },
	{ "%1 is changing packages right now.",
		"%1 sta modificando i pacchetti proprio ora.",
		"%1이(가) 지금 패키지를 변경하고 있습니다.",
		"%1 が今パッケージを変更しています。" },
	{ "Wait until it has finished: two package changes at once can fail.",
		"Attendi che finisca: due modifiche ai pacchetti insieme possono "
		"fallire.",
		"끝날 때까지 기다리십시오. 패키지 변경 두 개를 동시에 하면 실패할 수 "
		"있습니다.",
		"終わるまで待ってください。パッケージ変更を同時に二つ行うと失敗する"
		"ことがあります。" },
	{ "Little free space on %1: %2 free, about %3 needed.",
		"Poco spazio libero su %1: %2 liberi, ne servono circa %3.",
		"%1에 빈 공간이 적습니다: %2 남음, 약 %3 필요.",
		"%1 の空き容量が少なくなっています: 空き %2、必要なのは約 %3 です。" },
	{ "It should fit, but the disk will be nearly full afterwards. Making "
		"room first is safer.",
		"Dovrebbe starci, ma poi il disco sarà quasi pieno. È più sicuro "
		"liberare spazio prima.",
		"들어가기는 하겠지만 그 뒤 디스크가 거의 가득 찹니다. 먼저 공간을 "
		"확보하는 편이 안전합니다.",
		"収まるはずですが、その後ディスクはほぼいっぱいになります。先に空きを"
		"作るほうが安全です。" },
	{ "Downloads cannot be saved in %1.",
		"Non è possibile salvare i download in %1.",
		"%1에 다운로드를 저장할 수 없습니다.",
		"%1 にダウンロードを保存できません。" },
	{ "The folder is not writable, or the disk is read-only.",
		"La cartella non è scrivibile, oppure il disco è di sola lettura.",
		"폴더에 쓸 수 없거나 디스크가 읽기 전용입니다.",
		"フォルダーに書き込めないか、ディスクが読み取り専用です。" },
	{ "The list of trusted certificates (%1) is missing, so no secure "
		"download can be checked.",
		"Manca l'elenco dei certificati attendibili (%1), quindi nessun "
		"download sicuro può essere verificato.",
		"신뢰하는 인증서 목록(%1)이 없어 보안 다운로드를 확인할 수 없습니다.",
		"信頼する証明書の一覧 (%1) がないため、安全なダウンロードを確認"
		"できません。" },
	{ "Reinstall the ca_root_certificates package.",
		"Reinstalla il pacchetto ca_root_certificates.",
		"ca_root_certificates 패키지를 다시 설치하십시오.",
		"ca_root_certificates パッケージを再インストールしてください。" },
	{ "The clock says %1.", "L'orologio segna %1.",
		"시계가 %1을(를) 가리키고 있습니다.", "時計が %1 になっています。" },
	{ "Secure connections fail while the date is wrong. Set it in Time "
		"preferences.",
		"Le connessioni sicure falliscono finché la data è sbagliata. "
		"Impostala nelle preferenze Ora.",
		"날짜가 틀리면 보안 연결이 실패합니다. 시간 설정에서 맞추십시오.",
		"日付が間違っていると安全な接続は失敗します。「時刻」の設定で直して"
		"ください。" },
	{ "This computer is not connected to a network, so the package cannot "
		"be downloaded.",
		"Questo computer non è connesso a una rete, quindi il pacchetto non "
		"può essere scaricato.",
		"이 컴퓨터가 네트워크에 연결되어 있지 않아 패키지를 내려받을 수 "
		"없습니다.",
		"このコンピューターはネットワークにつながっていないため、パッケージを"
		"ダウンロードできません。" },
	{ "Connect in Network preferences (or join a Wi-Fi network), then try "
		"again.",
		"Connettiti nelle preferenze di Rete (o a una rete Wi-Fi), poi "
		"riprova.",
		"네트워크 설정에서 연결하거나 Wi-Fi 네트워크에 접속한 뒤 다시 "
		"시도하십시오.",
		"「ネットワーク」の設定で接続するか Wi-Fi ネットワークに参加してから、"
		"もう一度試してください。" },
	{ "This computer is not connected to a network, so pkgman cannot "
		"download anything the package needs.",
		"Questo computer non è connesso a una rete, quindi pkgman non può "
		"scaricare nulla di ciò che serve al pacchetto.",
		"이 컴퓨터가 네트워크에 연결되어 있지 않아 pkgman이 패키지에 필요한 "
		"것을 내려받을 수 없습니다.",
		"このコンピューターはネットワークにつながっていないため、pkgman は"
		"パッケージに必要なものをダウンロードできません。" },
	{ "A package that needs nothing new still installs. Otherwise connect "
		"in Network preferences first.",
		"Un pacchetto che non richiede nulla di nuovo si installa comunque. "
		"Altrimenti connettiti prima nelle preferenze di Rete.",
		"새로 필요한 것이 없는 패키지는 그래도 설치됩니다. 그렇지 않다면 먼저 "
		"네트워크 설정에서 연결하십시오.",
		"新しく必要なものがないパッケージならインストールできます。そうで"
		"なければ、先に「ネットワーク」の設定で接続してください。" },
	{ "%1 cannot be found: its name does not resolve (DNS).",
		"%1 non si trova: il nome non viene risolto (DNS).",
		"%1을(를) 찾을 수 없습니다: 이름을 주소로 바꾸지 못합니다(DNS).",
		"%1 が見つかりません: 名前を解決できません (DNS)。" },
	{ "%1 cannot be found: no DNS server is set.",
		"%1 non si trova: non è impostato alcun server DNS.",
		"%1을(를) 찾을 수 없습니다: DNS 서버가 설정되어 있지 않습니다.",
		"%1 が見つかりません: DNS サーバーが設定されていません。" },
	{ "%1 cannot be reached: there is no route to it.",
		"%1 non è raggiungibile: non c'è un percorso verso di esso.",
		"%1에 닿을 수 없습니다: 가는 경로가 없습니다.",
		"%1 に到達できません: そこへの経路がありません。" },
	{ "%1 refused the connection.", "%1 ha rifiutato la connessione.",
		"%1이(가) 연결을 거부했습니다.", "%1 が接続を拒否しました。" },
	{ "%1 did not answer within %2 seconds.",
		"%1 non ha risposto entro %2 secondi.",
		"%1이(가) %2초 안에 응답하지 않았습니다.",
		"%1 が %2 秒以内に応答しませんでした。" },
	{ "The certificate of %1 is not accepted.",
		"Il certificato di %1 non è accettato.",
		"%1의 인증서를 받아들일 수 없습니다.",
		"%1 の証明書を受け入れられません。" },
	{ "%1 answered with a server error (%2).",
		"%1 ha risposto con un errore del server (%2).",
		"%1이(가) 서버 오류(%2)로 응답했습니다.",
		"%1 がサーバーエラー (%2) を返しました。" },
	{ "%1 answers, but has no repository data at %2.",
		"%1 risponde, ma non ha dati di repository in %2.",
		"%1은(는) 응답하지만 %2에 저장소 데이터가 없습니다.",
		"%1 は応答しますが、%2 にリポジトリのデータがありません。" },
	{ "The network is up, but names do not resolve. Check the DNS servers in "
		"Network preferences, or reconnect so they are set again.",
		"La rete funziona, ma i nomi non vengono risolti. Controlla i server "
		"DNS nelle preferenze di Rete, o riconnettiti perché vengano "
		"reimpostati.",
		"네트워크는 연결되어 있지만 이름을 주소로 바꾸지 못합니다. 네트워크 "
		"설정에서 DNS 서버를 확인하거나, 다시 연결해 새로 설정되게 하십시오.",
		"ネットワークはつながっていますが、名前を解決できません。「ネット"
		"ワーク」の設定で DNS サーバーを確認するか、接続し直して設定し直して"
		"ください。" },
	{ "Set a DNS server in Network preferences, or reconnect so DHCP sets "
		"one.",
		"Imposta un server DNS nelle preferenze di Rete, o riconnettiti perché "
		"lo imposti il DHCP.",
		"네트워크 설정에서 DNS 서버를 지정하거나, 다시 연결해 DHCP가 설정하게 "
		"하십시오.",
		"「ネットワーク」の設定で DNS サーバーを指定するか、接続し直して DHCP "
		"に設定させてください。" },
	{ "Check the connection (cable or Wi-Fi) and the gateway in Network "
		"preferences.",
		"Controlla la connessione (cavo o Wi-Fi) e il gateway nelle "
		"preferenze di Rete.",
		"연결(케이블 또는 Wi-Fi)과 네트워크 설정의 게이트웨이를 "
		"확인하십시오.",
		"接続 (ケーブルまたは Wi-Fi) と「ネットワーク」の設定のゲートウェイを"
		"確認してください。" },
	{ "The server may be down, or a firewall or proxy blocks it. Try again "
		"later.",
		"Il server potrebbe essere fuori servizio, o un firewall o un proxy lo "
		"blocca. Riprova più tardi.",
		"서버가 멈췄거나 방화벽이나 프록시가 막고 있을 수 있습니다. 나중에 다시 "
		"시도하십시오.",
		"サーバーが止まっているか、ファイアウォールやプロキシが遮っている"
		"可能性があります。後でもう一度試してください。" },
	{ "Check the date and time in Time preferences: a wrong clock is the "
		"usual cause.",
		"Controlla data e ora nelle preferenze Ora: di solito la causa è un "
		"orologio sbagliato.",
		"시간 설정에서 날짜와 시각을 확인하십시오. 대개 시계가 틀린 것이 "
		"원인입니다.",
		"「時刻」の設定で日付と時刻を確認してください。たいていは時計の"
		"ずれが原因です。" },
	{ "The trouble is on the server's side. Try again later.",
		"Il problema è dalla parte del server. Riprova più tardi.",
		"서버 쪽 문제입니다. 나중에 다시 시도하십시오.",
		"サーバー側の問題です。後でもう一度試してください。" },
	{ "The repository's address may be wrong or out of date: check it with "
		"\"pkgman list-repos\".",
		"L'indirizzo del repository potrebbe essere sbagliato o non più "
		"valido: controllalo con \"pkgman list-repos\".",
		"저장소 주소가 틀렸거나 오래되었을 수 있습니다. \"pkgman list-repos\""
		"로 확인하십시오.",
		"リポジトリのアドレスが間違っているか古い可能性があります。"
		"\"pkgman list-repos\" で確認してください。" },
	{ "Try again later. If it keeps happening, something on the way "
		"interferes with the connection.",
		"Riprova più tardi. Se continua a succedere, qualcosa lungo il "
		"percorso disturba la connessione.",
		"나중에 다시 시도하십시오. 계속 그렇다면 중간의 무언가가 연결을 "
		"방해하고 있습니다.",
		"後でもう一度試してください。何度も起きる場合は、途中の何かが接続を"
		"妨げています。" },
	{ "The package cannot be downloaded.",
		"Il pacchetto non può essere scaricato.",
		"패키지를 내려받을 수 없습니다.",
		"パッケージをダウンロードできません。" },
	{ "pkgman cannot download from the repository %1 now.",
		"Ora pkgman non può scaricare dal repository %1.",
		"pkgman이 지금은 저장소 %1에서 내려받을 수 없습니다.",
		"pkgman は今リポジトリ %1 からダウンロードできません。" },
	{ "The signed repository's list cannot be checked, so its packages "
		"count as unsigned.",
		"L'elenco del repository firmato non può essere verificato, quindi i "
		"suoi pacchetti contano come non firmati.",
		"서명된 저장소의 목록을 확인할 수 없어 그 패키지는 서명되지 않은 "
		"것으로 취급됩니다.",
		"署名付きリポジトリの一覧を確認できないため、そのパッケージは署名"
		"なしとして扱われます。" },
	{ "Packages pkgman will download from the repositories: %1 (%2).",
		"Pacchetti che pkgman scaricherà dai repository: %1 (%2).",
		"pkgman이 저장소에서 내려받을 패키지: %1개(%2).",
		"pkgman がリポジトリからダウンロードするパッケージ: %1 個 (%2)。" },
	{ "Size not known for %1 of them.",
		"Per %1 di essi la dimensione non è nota.",
		"그중 %1개는 크기를 알 수 없습니다.",
		"そのうち %1 個はサイズがわかりません。" },
	// Pre-install check: space for the download, will it run here (1.4.0)
	{ "%1 does not work with this system build: it requires %2.",
		"%1 non funziona con questa build del sistema: richiede %2.",
		"%1은(는) 이 시스템 빌드에서 동작하지 않습니다: %2을(를) 요구합니다.",
		"%1 はこのシステムのビルドでは動きません: %2 が必要です。" },
	{ "%1 is built for one particular system build, %2 (it requires "
		"%3).",
		"%1 è compilato per una sola build del sistema, %2 (richiede %3).",
		"%1은(는) 특정 시스템 빌드 %2 전용으로 만들어졌습니다(%3 요구).",
		"%1 は特定のシステムビルド %2 専用に作られています (%3 が必要)。" },
	{ "%1 needs %2, which this system does not have.",
		"%1 richiede %2, che questo sistema non ha.",
		"%1에는 %2이(가) 필요한데, 이 시스템에는 없습니다.",
		"%1 には %2 が必要ですが、このシステムにはありません。" },
	{ "%1 needs a newer system: it requires %2.",
		"%1 richiede un sistema più recente: %2.",
		"%1에는 더 새로운 시스템이 필요합니다: %2을(를) 요구합니다.",
		"%1 にはもっと新しいシステムが必要です: %2 が必要です。" },
	{ "About %1 is needed (a safety margin included), and %2 is free: "
		"%3 short.",
		"Servono circa %1 (margine di sicurezza compreso) e ne sono "
		"liberi %2: mancano %3.",
		"약 %1이(가) 필요하고(여유분 포함) 빈 공간은 %2이므로 %3이(가) 부족합니다.",
		"約 %1 が必要で (安全のための余裕を含む)、空きは %2 です: %3 足りません。" },
	{ "Download size: %1.",
		"Dimensione del download: %1.",
		"다운로드 크기: %1.",
		"ダウンロードのサイズ: %1。" },
	{ "Download that one",
		"Scarica quello",
		"그것을 다운로드",
		"そちらをダウンロード" },
	{ "Drivers and other parts of the system like this one work only on "
		"the build they were made for; on another one the computer may "
		"not even start. Get the version of the package made for this "
		"build (ask its author, or look where it came from), or update "
		"the system to that build if it is offered for this computer.",
		"Driver e altre parti del sistema come questa funzionano solo "
		"sulla build per cui sono stati fatti; su un'altra il computer "
		"potrebbe non avviarsi nemmeno. Procurati la versione del "
		"pacchetto fatta per questa build (chiedi all'autore o guarda da "
		"dove viene), oppure aggiorna il sistema a quella build se è "
		"disponibile per questo computer.",
		"이런 드라이버나 시스템 구성 요소는 만들어진 빌드에서만 동작하며, 다른 빌드에서는 컴퓨터가 아예 시작되지 않을 수도 "
		"있습니다. 이 빌드용으로 만든 패키지 버전을 구하거나(제작자에게 문의하거나 받은 곳을 확인), 이 컴퓨터에 그 "
		"빌드가 제공된다면 시스템을 그 빌드로 업데이트하십시오.",
		"このようなドライバーやシステムの部品は、作られたビルドの上でしか動きません。別のビルドではコンピューターが起動しなくなることもあります。このビルド用に作られたパッケージを入手する "
		"(作者に尋ねるか入手元を確認する) "
		"か、このコンピューター向けにそのビルドが提供されているならシステムをそのビルドに更新してください。" },
	{ "Free at least %1 on %2 (empty the Trash, delete downloads and "
		"packages you no longer need).",
		"Libera almeno %1 su %2 (svuota il Cestino, elimina i download e "
		"i pacchetti che non servono più).",
		"%2에서 최소 %1을(를) 확보하십시오(휴지통 비우기, 필요 없는 다운로드와 패키지 삭제).",
		"%2 で少なくとも %1 を空けてください (ゴミ箱を空にする、不要なダウンロードやパッケージを消す)。" },
	{ "Install that one",
		"Installa quello",
		"그것을 설치",
		"そちらをインストール" },
	{ "Install the package of the program itself (the one without "
		"_source in its name).",
		"Installa il pacchetto del programma stesso (quello senza _source "
		"nel nome).",
		"프로그램 자체의 패키지(이름에 _source가 없는 것)를 설치하십시오.",
		"プログラム本体のパッケージ (名前に _source がないもの) をインストールしてください。" },
	{ "Installed %1.",
		"%1 installato.",
		"%1을(를) 설치했습니다.",
		"%1 をインストールしました。" },
	{ "It is made for another kind of Haiku system. Look for the "
		"package made for %1.",
		"È fatto per un altro tipo di sistema Haiku. Cerca il pacchetto "
		"fatto per %1.",
		"다른 종류의 Haiku 시스템용입니다. %1용으로 만든 패키지를 찾으십시오.",
		"別の種類の Haiku システム用です。%1 用に作られたパッケージを探してください。" },
	{ "It needs a 32-bit gcc2 hybrid system with the x86 secondary "
		"architecture (haiku_x86). Look for the package made for %1.",
		"Richiede un sistema ibrido gcc2 a 32 bit con l'architettura "
		"secondaria x86 (haiku_x86). Cerca il pacchetto fatto per %1.",
		"x86 보조 아키텍처(haiku_x86)가 있는 32비트 gcc2 하이브리드 시스템이 필요합니다. %1용으로 만든 "
		"패키지를 찾으십시오.",
		"x86 セカンダリアーキテクチャ (haiku_x86) のある 32 ビット gcc2 ハイブリッドシステムが必要です。%1 "
		"用に作られたパッケージを探してください。" },
	{ "Look for a newer version of the package, made for this system.",
		"Cerca una versione più recente del pacchetto, fatta per questo "
		"sistema.",
		"이 시스템용으로 만든 더 새로운 버전의 패키지를 찾으십시오.",
		"このシステム用に作られた、新しいバージョンのパッケージを探してください。" },
	{ "Looking for a version of %1 made for this system ...",
		"Cerco una versione di %1 fatta per questo sistema ...",
		"이 시스템용 %1 버전을 찾는 중입니다 ...",
		"このシステム用の %1 を探しています ..." },
	{ "Looking for the package made for this computer ...",
		"Cerco il pacchetto fatto per questo computer ...",
		"이 컴퓨터용 패키지를 찾는 중입니다 ...",
		"このコンピューター用のパッケージを探しています ..." },
	{ "No configured repository has a version of %1 for this system.",
		"Nessun repository configurato ha una versione di %1 per questo "
		"sistema.",
		"설정된 저장소 중에 이 시스템용 %1 버전이 있는 곳이 없습니다.",
		"設定されたリポジトリには、このシステム用の %1 がありません。" },
	{ "Not enough free space on %1 for the download and the install.",
		"Spazio libero insufficiente su %1 per il download e "
		"l'installazione.",
		"%1에 다운로드와 설치에 필요한 빈 공간이 부족합니다.",
		"%1 にはダウンロードとインストールに必要な空き容量がありません。" },
	{ "Not enough free space on %1 for the download.",
		"Spazio libero insufficiente su %1 per il download.",
		"%1에 다운로드에 필요한 빈 공간이 부족합니다.",
		"%1 にはダウンロードに必要な空き容量がありません。" },
	{ "Not enough free space on %1 for the install.",
		"Spazio libero insufficiente su %1 per l'installazione.",
		"%1에 설치에 필요한 빈 공간이 부족합니다.",
		"%1 にはインストールに必要な空き容量がありません。" },
	{ "Nothing was downloaded.",
		"Non è stato scaricato nulla.",
		"아무것도 다운로드하지 않았습니다.",
		"何もダウンロードしていません。" },
	{ "Or connect or mount another volume with room: the download then "
		"goes there by itself.",
		"Oppure collega o monta un altro volume con spazio: il download "
		"andrà lì da solo.",
		"또는 공간이 있는 다른 볼륨을 연결하거나 마운트하십시오. 그러면 다운로드가 자동으로 그곳에 저장됩니다.",
		"または空きのある別のボリュームを接続かマウントしてください。ダウンロードは自動的にそちらに保存されます。" },
	{ "Or make the volume bigger (a larger partition, or a larger "
		"virtual disk in a virtual machine). A full disk leaves "
		"half-written packages behind.",
		"Oppure ingrandisci il volume (una partizione più grande, o un "
		"disco virtuale più grande in una macchina virtuale). Un disco "
		"pieno lascia pacchetti scritti a metà.",
		"또는 볼륨을 키우십시오(더 큰 파티션, 가상 머신이라면 더 큰 가상 디스크). 디스크가 가득 차면 반쯤 기록된 "
		"패키지가 남습니다.",
		"またはボリュームを大きくしてください "
		"(大きなパーティション、仮想マシンなら大きな仮想ディスク)。ディスクがいっぱいだと書きかけのパッケージが残ります。" },
	{ "Programs are built for one kind of processor. Look for the "
		"package made for %1 (its file name ends in -%1.hpkg or "
		"-any.hpkg).",
		"I programmi sono compilati per un solo tipo di processore. Cerca "
		"il pacchetto fatto per %1 (il nome del file finisce con -%1.hpkg "
		"o -any.hpkg).",
		"프로그램은 한 종류의 프로세서용으로 빌드됩니다. %1용으로 만든 패키지를 찾으십시오(파일 이름이 -%1.hpkg "
		"또는 -any.hpkg로 끝납니다).",
		"プログラムは一種類のプロセッサー用にビルドされます。%1 用に作られたパッケージを探してください (ファイル名が "
		"-%1.hpkg か -any.hpkg で終わるもの)。" },
	{ "The repository %1 has %2, made for this system.",
		"Il repository %1 ha %2, fatto per questo sistema.",
		"저장소 %1에 이 시스템용 %2이(가) 있습니다.",
		"リポジトリ %1 に、このシステム用の %2 があります。" },
	{ "The repository %1 has %2, made for this system. Install that one "
		"instead?",
		"Il repository %1 ha %2, fatto per questo sistema. Installare "
		"quello al suo posto?",
		"저장소 %1에 이 시스템용 %2이(가) 있습니다. 대신 그것을 설치하시겠습니까?",
		"リポジトリ %1 に、このシステム用の %2 があります。代わりにそちらをインストールしますか?" },
	{ "The same place has %1, made for this computer. Download that one "
		"instead?",
		"Nello stesso posto c'è %1, fatto per questo computer. Scaricare "
		"quello al suo posto?",
		"같은 곳에 이 컴퓨터용 %1이(가) 있습니다. 대신 그것을 다운로드하시겠습니까?",
		"同じ場所に、このコンピューター用の %1 があります。代わりにそちらをダウンロードしますか?" },
	{ "The size of the download is not known yet; the free space is "
		"checked again once it has arrived.",
		"La dimensione del download non è ancora nota; lo spazio libero "
		"viene ricontrollato quando è arrivato.",
		"다운로드 크기를 아직 알 수 없습니다. 다운로드가 끝나면 빈 공간을 다시 확인합니다.",
		"ダウンロードのサイズはまだわかりません。届いてから空き容量をもう一度確認します。" },
	{ "There is not enough room for the download in %1, so it is saved "
		"on %2 instead (and deleted after the install).",
		"In %1 non c'è spazio sufficiente per il download, quindi viene "
		"salvato su %2 (e cancellato dopo l'installazione).",
		"%1에는 다운로드할 공간이 부족하여 대신 %2에 저장합니다(설치 후 삭제합니다).",
		"%1 にはダウンロードする空きがないため、代わりに %2 に保存します (インストール後に削除します)。" },
	{ "This package is built for %1, a secondary architecture this "
		"system does not have.",
		"Questo pacchetto è compilato per %1, un'architettura secondaria "
		"che questo sistema non ha.",
		"이 패키지는 이 시스템에 없는 보조 아키텍처 %1용으로 빌드되었습니다.",
		"このパッケージは、このシステムにないセカンダリアーキテクチャ %1 用にビルドされています。" },
	{ "This system is %1.",
		"Questo sistema è %1.",
		"이 시스템은 %1입니다.",
		"このシステムは %1 です。" },
	{ "Update the system first (SoftwareUpdater, or \"pkgman "
		"full-sync\" in Terminal), restart, then try again.",
		"Prima aggiorna il sistema (SoftwareUpdater, o \"pkgman "
		"full-sync\" nel Terminale), riavvia, poi riprova.",
		"먼저 시스템을 업데이트하고(SoftwareUpdater 또는 터미널에서 \"pkgman full-sync\") 다시 "
		"시작한 다음 다시 시도하십시오.",
		"先にシステムを更新し (SoftwareUpdater、またはターミナルで \"pkgman "
		"full-sync\")、再起動してからもう一度試してください。" },
};


std::string
DetectLanguage()
{
	const char* forced = getenv("RIW_LANG");
	if (forced != NULL && forced[0] != '\0')
		return std::string(forced, 0, 2);

	// The Locale preferences' own settings file. BLocaleRoster would read the
	// same list, but it lives in liblocale on older Haiku and in libbe on
	// newer, and one binary should run on both.
	BPath path;
	BMessage languages;
	BFile file;
	if (find_directory(B_USER_SETTINGS_DIRECTORY, &path) == B_OK
		&& path.Append("Locale settings") == B_OK
		&& file.SetTo(path.Path(), B_READ_ONLY) == B_OK
		&& languages.Unflatten(&file) == B_OK) {
		const char* language;
		for (int32 i = 0; languages.FindString("language", i, &language) == B_OK;
				i++) {
			std::string code(language, 0, 2);
			if (code == "en" || code == "it" || code == "ko" || code == "ja")
				return code;
		}
	}
	return "en";
}


const std::string&
Language()
{
	static const std::string language = DetectLanguage();
	return language;
}


const std::map<std::string, const char*>&
Table()
{
	static std::map<std::string, const char*> table;
	if (!table.empty() || Language() == "en")
		return table;
	for (size_t i = 0; i < sizeof(kTranslations) / sizeof(kTranslations[0]);
			i++) {
		const Translation& t = kTranslations[i];
		const char* text = Language() == "it" ? t.it
			: Language() == "ko" ? t.ko : t.ja;
		table[t.en] = text;
	}
	return table;
}

} // namespace


const char*
T(const char* english)
{
	const std::map<std::string, const char*>& table = Table();
	std::map<std::string, const char*>::const_iterator found
		= table.find(english);
	return found == table.end() ? english : found->second;
}


std::string
TF(const char* english, const std::string& a1, const std::string& a2,
	const std::string& a3)
{
	std::string text = T(english);
	const std::string* args[] = { &a1, &a2, &a3 };
	for (size_t pos = 0; (pos = text.find('%', pos)) != std::string::npos;) {
		if (pos + 1 < text.size() && text[pos + 1] >= '1'
			&& text[pos + 1] <= '3') {
			const std::string& value = *args[text[pos + 1] - '1'];
			text.replace(pos, 2, value);
			pos += value.size();
		} else
			pos++;
	}
	return text;
}


const char*
CurrentLanguage()
{
	return Language().c_str();
}
