<img src="icon.png" width="64" align="left" alt="">

# Haiku 用 R InstallWizard

[English](README.md) · [한국어](README.ko.md)

ターミナルを使わずに Haiku のパッケージをインストールします。`.hpkg` をウィンドウにドロップするか GitHub のアドレスを入力し、誰にインストールするかと、デスクトップにもアイコンを作るかを選ぶだけです。

![デスクトップの .hpkg を R InstallWizard にドラッグしているところ](screenshots/drag.png)

![誰にインストールするかを尋ねるダイアログ](screenshots/ask.png)

![インストールが終わり、デスクトップにアイコンができたところ](screenshots/done.png)

- **`.hpkg` をドロップすると**インストールします。すべてのユーザー (システム) か自分だけ (ホーム) かを選べます。
- **GitHub のアドレスを入力すると** (`https://github.com/所有者/リポジトリ`、リリースのページ、または `.hpkg` への直接リンク)、このコンピューターのアーキテクチャ用のパッケージがある最新のリリースをダウンロードしてインストールします。
  ダウンロード中にネットワークが切れても、受け取った分は残します。数回は自動でもう一度試し、それでもだめなら再試行するか尋ね、止まったところから続きを受け取ります (サーバーが続きを送れない場合は最初から)。受け取り終えたファイルは、インストールする前にいつもどおり検査します。
- **プログラムやそのフォルダーをドロップすると**パッケージを作ります。名前、バージョン、作成者、ソースのリンク、インストール先 (アプリケーション、設定、コマンドライン) を尋ねます。ソースフォルダーも一緒にドロップすると `_source` パッケージも作ります。

画面は英語、イタリア語、韓国語、日本語に対応し、Locale 設定の言語リストのうち最初に現れるものを使います。

## 安全のために

pkgman に何かを変更させる前に、R InstallWizard はパッケージの名前、バージョン、アーキテクチャ、提供元、必要なもの、ファイルの SHA-256 と入手元を表示し、次のことを確かめます。

- **まずシステム。** 何かをダウンロードしたりインストールしたりする前に、R AppMarket のシステムチェックと同じように、インストールを失敗させるものを調べ、何が問題でどうすればよいかを伝えます。パッケージが入るボリュームの空き容量 (pkgman の計画が出た後はダウンロードする分も)、`packages/administrative` に終わっていないパッケージ変更が残っていないか (先に再起動)、ほかのパッケージツールが作業中でないか、`package_daemon` が動いているか、時計、そしてネットワーク、設定されたリポジトリ、ダウンロード先が応答するかを確かめ、ネットワークがない場合、DNS の失敗、サーバーが応答しない場合、サーバーエラーを区別します。警告は**それでもインストール**で先へ進めます。問題があれば、何も変更する前にインストールを止めます。すべて問題なければログに 1 行だけ残します。
- **署名されたリポジトリ。** pkgman.rainygirl.com (パッケージのアーキテクチャのリポジトリ) から `SHA256SUMS` と `SHA256SUMS.sig` をダウンロードし、アプリに組み込まれた鍵で Ed25519 署名を確認します。この一覧にこのパッケージ (名前、バージョン、アーキテクチャ) がこのファイルの SHA-256 とともに載っていれば、誰から受け取ったファイルでも**署名付きリポジトリと一致**と表示します。署名鍵の SHA-256 フィンガープリント (DER 形式) は次のとおりです。

  `1d8a1481ca875e514d02c9ee36f1e95c3dadaa82e7505eef8aaae8208ce2b323`

  最初の鍵を廃止するときだけ使う予備の鍵も受け付けます。

  `6067a46eeae3cbeaed0d7dabbe75e1da342870f3f795d98b7f8c62fe76523c7a`

  手動で確認するには [verify-repo.sh](https://pkgman.rainygirl.com/verify-repo.sh) をダウンロードして `sh verify-repo.sh` を実行してください。同じフィンガープリントが表示されます。
- **リリースのチェックサム。** GitHub からは `https://` のアドレスだけを使います (通常の `http` へのリダイレクトは拒否します)。リリースに `<ファイル>.sha256` や `SHA256SUMS` の一覧も公開されていれば、ダウンロードしたファイルをそれと照合し、一致しなければ何もインストールしません。
- **それ以外のファイル** (ほかの場所から入手したもの、チェックサムのないリリース) は、ファイルの SHA-256 とともに**署名された入手元ではありません**という警告を出し、確認を受けたときだけインストールします。
- **アーキテクチャとインストール済みのバージョン。** ほかのアーキテクチャ用のパッケージは理由を説明してインストールしません。同じバージョンかより新しいバージョンがすでにインストールされていれば、そう伝えて pkgman を実行しません。
- **pkgman の計画。** インストールはまず実行せずに pkgman に尋ねます。どのリポジトリにもない必要なものは一覧で示します。pkgman が要求していないパッケージの削除、いずれかのパッケージのダウングレード、システムパッケージ (`haiku`、`haiku_loader`、`haiku_x86`) の変更を行うことになる場合、R InstallWizard は中止してその変更を一覧にします。計画を立てる途中で pkgman が異常終了した場合は、何も変更していないことを伝えます。

## pkgman でインストール

| Haiku | コマンド |
| --- | --- |
| 32 ビット x86 (x86_gcc2) | `pkgman add-repo https://pkgman.rainygirl.com/x86_gcc2`<br>`pkgman install rinstallwizard_x86` |
| x86_64 | `pkgman add-repo https://pkgman.rainygirl.com/x86_64`<br>`pkgman install rinstallwizard` |
| arm64 | `pkgman install rinstallwizard` (RENKU イメージにはリポジトリが登録済みです) |

GitHub の各リリースには 3 つのアーキテクチャの `.hpkg` も添付されているので、R InstallWizard に `rainygirl/renkuos-rinstallwizard` と入力して自分自身をインストールすることもできます。

インストール後、Deskbar → Applications から **R InstallWizard** を起動してください。Tracker で `.hpkg` ファイルの **Open with** からも開けます。

または 1 行のコマンドでも入れられます。アーキテクチャに合うリポジトリを自動で選びます ([説明](https://github.com/rainygirl/renkuos-rappmarket/blob/main/README.ja.md)):

```sh
curl -fsSL https://raw.githubusercontent.com/rainygirl/renkuos-rappmarket/main/install.sh | sh -s -- rinstallwizard
```

## ソースからビルド

Haiku 上で `openssl3_devel` (32 ビットのシステムでは `openssl3_x86_devel`) をインストールしてからビルドします。

```sh
make                # x86_64、arm64
setarch x86 make    # 32 ビットの x86_gcc2 システム
```

ほかのシステムからのクロスビルドは `tools/cross-build.sh`、パッケージの作成は `tools/make-hpkg.sh` を参照してください。安全のための確認とシステムチェックは `tests/run-host-tests.sh` で開発用のコンピューター上でテストできます (OpenSSL 3 と curl が必要です)。

## ライセンス

MIT

## AI の利用について

R InstallWizard の一部は AI コーディングツール (Anthropic の Claude) の支援を受けて開発しました。
すべてのコードは作者がレビューし、テストしています。
