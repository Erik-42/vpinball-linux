// license:GPLv3+

#include "core/stdafx.h"
#include "I18n.h"

#include "core/Settings.h"
#include "core/SettingsService.h"

#include <cstring>

namespace VPX::I18n
{

namespace
{

   // Translation table: English label used as key, then the translations.
   // A missing cell (nullptr or empty) falls back to the English label.
   struct Entry
   {
      const char *en;
      const char *fr;
      const char *es;
      const char *ru;
      const char *zh;
      const char *ja;
   };

   // Keep entries sorted by 'en' for readability and to make duplicates obvious.
   constexpr Entry s_entries[] = {
      // Menu bar
      { "Debug", "Débogage", "Depuración", "Отладка", "调试", "デバッグ" },
      { "Edit", "Édition", "Edición", "Правка", "编辑", "編集" },
      { "File", "Fichier", "Archivo", "Файл", "文件", "ファイル" },
      { "Object", "Objet", "Objeto", "Объект", "对象", "オブジェクト" },
      { "Tools", "Outils", "Herramientas", "Инструменты", "工具", "ツール" },
      { "View", "Affichage", "Ver", "Вид", "视图", "表示" },

      // Tools menu
      { "IA Assistant", "Assistant IA", "Asistente IA", "ИИ-помощник", "IA 助手", "IA アシスタント" },
      { "Analyse Table", "Analyser la table", "Analizar la mesa", "Анализ стола", "分析桌面", "テーブルを分析" },
      { "Improvement Suggestions", "Suggestions d'amélioration", "Sugerencias de mejora", "Предложения по улучшению", "改进建议", "改善提案" },
      { "Attach Table Context", "Attacher contexte table", "Añadir contexto de mesa", "Приложить контекст стола", "附加桌面上下文", "テーブル情報を添付" },
      { "Attach Selection", "Attacher sélection", "Añadir selección", "Приложить выделение", "附加所选内容", "選択を添付" },
      { "Open Chat...", "Ouvrir le chat…", "Abrir el chat…", "Открыть чат…", "打开聊天…", "チャットを開く…" },
      { "Light States", "États des lampes", "Estados de luces", "Состояния ламп", "灯光状态", "ライト状態" },
      { "All Lights", "Toutes les lampes", "Todas las luces", "Все лампы", "全部灯光", "全ライト" },
      { "Manage Plugins...", "Gérer les plugins…", "Gestionar plugins…", "Управление плагинами…", "管理插件…", "プラグイン管理…" },
      { "Table Report...", "Rapport de table…", "Informe de la mesa…", "Отчёт по столу…", "桌面报告…", "テーブルレポート…" },
      { "Inspect Renderer...", "Inspecter le rendu…", "Inspeccionar el render…", "Инспектор рендера…", "检查渲染…", "レンダラーを検査…" },
      { "Open the report written next to the table", "Ouvrir le rapport écrit à côté de la table", "Abrir el informe escrito junto a la mesa", "Открыть отчёт рядом со столом",
         "打开桌面旁边的报告", "テーブル横のレポートを開く" },
      { "No report yet: Tools > IA Assistant > Analyse Table", "Aucun rapport : Tools > IA Assistant > Analyser la table", "Aún no hay informe: Tools > IA Assistant > Analizar la mesa",
         "Отчёта пока нет: Tools > IA Assistant > Анализ стола", "尚无报告：Tools > IA Assistant > 分析桌面", "レポートがありません: Tools > IA Assistant > テーブルを分析" },

      // Preferences
      { "Preferences", "Préférences", "Preferencias", "Настройки", "首选项", "環境設定" },
      { "Preferences...", "Préférences…", "Preferencias…", "Настройки…", "首选项…", "環境設定…" },
      { "Interface", "Interface", "Interfaz", "Интерфейс", "界面", "インターフェース" },
      { "Language", "Langue", "Idioma", "Язык", "语言", "言語" },
      { "Language of the editor menus and windows", "Langue des menus et fenêtres de l'éditeur", "Idioma de los menús y ventanas del editor", "Язык меню и окон редактора",
         "编辑器菜单和窗口的语言", "エディタのメニューとウィンドウの言語" },
      { "Chinese and Japanese need a system CJK font (restart the editor after switching)", "Le chinois et le japonais nécessitent une police CJK système (redémarrer l'éditeur après le changement)",
         "El chino y el japonés necesitan una fuente CJK del sistema (reinicia el editor tras el cambio)", "Китайский и японский требуют системного шрифта CJK (перезапустите редактор)",
         "中文和日文需要系统 CJK 字体（切换后请重启编辑器）", "中国語と日本語にはシステムの CJK フォントが必要です（切り替え後にエディタを再起動してください）" },
      { "Restart the editor to load the Chinese/Japanese font", "Redémarrer l'éditeur pour charger la police chinoise/japonaise",
         "Reinicia el editor para cargar la fuente china/japonesa", "Перезапустите редактор, чтобы загрузить шрифт для китайского/японского",
         "重启编辑器以加载中文/日文字体", "中国語/日本語フォントを読み込むにはエディタを再起動してください" },
      { "Navigation", "Navigation", "Navegación", "Навигация", "导航", "ナビゲーション" },
      { "Orbit && Zoom", "Orbite && Zoom", "Órbita && Zoom", "Орбита && Масштаб", "轨道 && 缩放", "軌道 && ズーム" },
      { "Input", "Entrée", "Entrada", "Ввод", "输入", "入力" },
      { "Orbit Around Selection", "Orbite autour de la sélection", "Orbitar alrededor de la selección", "Орбита вокруг выделения", "围绕所选旋转", "選択範囲を中心に回転" },
      { "Zoom To Mouse Position", "Zoom vers le curseur", "Zoom hacia el cursor", "Масштаб к курсору", "缩放至鼠标位置", "マウス位置にズーム" },
      { "Auto Depth (Orbit Around Point Under Cursor)", "Profondeur auto (orbite autour du point sous le curseur)", "Profundidad automática (orbitar alrededor del punto bajo el cursor)",
         "Автоглубина (орбита вокруг точки под курсором)", "自动深度（围绕光标下的点旋转）", "自動深度（カーソル下の点を中心に回転）" },
      { "Invert Zoom", "Inverser le zoom", "Invertir el zoom", "Инвертировать масштаб", "反转缩放", "ズームを反転" },
      { "Orbit Sensitivity", "Sensibilité de l'orbite", "Sensibilidad de órbita", "Чувствительность орбиты", "旋转灵敏度", "回転感度" },
      { "Alt + Drag Acts As Middle Button", "Alt + glisser = bouton du milieu", "Alt + arrastrar actúa como botón central", "Alt + перетаскивание = средняя кнопка", "Alt + 拖动相当于中键",
         "Alt + ドラッグを中ボタンとして使用" },
      { "Trackpad (Scroll Pans, Ctrl/Cmd+Scroll Zooms)", "Pavé tactile (défiler = panoramique, Ctrl/Cmd + défiler = zoom)", "Panel táctil (desplazar = panorámica, Ctrl/Cmd + desplazar = zoom)",
         "Тачпад (прокрутка = панорама, Ctrl/Cmd + прокрутка = масштаб)", "触控板（滚动平移，Ctrl/Cmd + 滚动缩放）", "タッチパッド（スクロールでパン、Ctrl/Cmd + スクロールでズーム）" },
      { "Emulate Numpad (Top Row Digits)", "Émuler le pavé numérique (chiffres du haut)", "Emular teclado numérico (dígitos superiores)", "Эмуляция цифрового блока (верхний ряд)",
         "模拟数字键盘（顶行数字）", "テンキーをエミュレート（上段の数字）" },
      { "Blender Transform Keys (G / R / S)", "Raccourcis Blender (G / R / S)", "Teclas de transformación Blender (G / R / S)", "Клавиши трансформации Blender (G / R / S)",
         "Blender 变换快捷键（G / R / S）", "Blender 変形キー（G / R / S）" },
      { "Field Of View", "Champ de vision", "Campo de visión", "Угол обзора", "视野", "視野角" },
      { "Selection Display", "Affichage de la sélection", "Visualización de selección", "Отображение выделения", "选择显示", "選択表示" },
      { "Edges", "Arêtes", "Bordes", "Рёбра", "边缘", "エッジ" },
      { "Edges + Tint", "Arêtes + teinte", "Bordes + tinte", "Рёбра + оттенок", "边缘 + 着色", "エッジ + 色付け" },
      { "Hidden", "Masquée", "Oculta", "Скрыто", "隐藏", "非表示" },

      // Plugins window
      { "Plugins", "Plugins", "Plugins", "Плагины", "插件", "プラグイン" },
      { "Plugins found in the plugin folders of this installation.", "Plugins trouvés dans les dossiers de plugins de cette installation.",
         "Plugins encontrados en las carpetas de plugins de esta instalación.", "Плагины, найденные в папках плагинов этой установки.", "在此安装的插件文件夹中找到的插件。",
         "このインストールのプラグインフォルダで見つかったプラグイン。" },
      { "Unchecking a plugin unloads it immediately and disables it for this table.", "Décocher un plugin le décharge immédiatement et le désactive pour cette table.",
         "Desmarcar un plugin lo descarga de inmediato y lo desactiva para esta mesa.", "Снятие флажка немедленно выгружает плагин и отключает его для этого стола.",
         "取消勾选会立即卸载该插件并为此桌面禁用它。", "チェックを外すと即座にアンロードされ、このテーブルでは無効になります。" },
      { "Enabled", "Activé", "Activado", "Включён", "启用", "有効" },
      { "Plugin", "Plugin", "Plugin", "Плагин", "插件", "プラグイン" },
      { "Version", "Version", "Versión", "Версия", "版本", "バージョン" },
      { "Author", "Auteur", "Autor", "Автор", "作者", "作者" },
      { "Library", "Bibliothèque", "Biblioteca", "Библиотека", "库", "ライブラリ" },
      { "State", "État", "Estado", "Состояние", "状态", "状態" },
      { "loaded", "chargé", "cargado", "загружен", "已加载", "読み込み済み" },
      { "Failed to load", "Échec du chargement de", "No se pudo cargar", "Не удалось загрузить", "加载失败：", "読み込みに失敗:" },
      { "The plugin you have disabled contributed to the script engine.\nTherefore, the script was stopped to prevent issues.",
         "Le plugin que vous avez désactivé contribuait au moteur de script.\nLe script a donc été arrêté pour éviter tout problème.",
         "El plugin que ha desactivado contribuía al motor de script.\nPor eso se detuvo el script para evitar problemas.",
         "Отключённый плагин участвовал в работе движка скриптов.\nСкрипт был остановлен во избежание проблем.",
         "您禁用的插件为脚本引擎提供了扩展。\n因此脚本已停止以避免出现问题。",
         "無効にしたプラグインはスクリプトエンジンに寄与していました。\n問題を避けるためスクリプトを停止しました。" },
      { "unloaded", "déchargé", "descargado", "выгружен", "未加载", "未読み込み" },
      { "built-in", "intégré", "integrado", "встроен", "内置", "内蔵" },
      { "Plugin folders:", "Dossiers de plugins :", "Carpetas de plugins:", "Папки плагинов:", "插件文件夹：", "プラグインフォルダ:" },
      { "Plugin contributed settings are edited from the in-game UI (F12).", "Les réglages apportés par un plugin se modifient dans le menu en jeu (F12).",
         "Los ajustes aportados por un plugin se editan en el menú en juego (F12).", "Настройки, добавленные плагином, изменяются в игровом меню (F12).",
         "插件提供的设置需在游戏内菜单 (F12) 中编辑。", "プラグインが提供する設定はゲーム内メニュー (F12) で編集します。" },

      // Table report window
      { "Table Report", "Rapport de table", "Informe de la mesa", "Отчёт по столу", "桌面报告", "テーブルレポート" },
      { "This table has no report yet.", "Cette table n'a pas encore de rapport.", "Esta mesa aún no tiene informe.", "У этого стола пока нет отчёта.", "此桌面尚无报告。",
         "このテーブルにはまだレポートがありません。" },
      { "Report not found", "Rapport introuvable", "Informe no encontrado", "Отчёт не найден", "找不到报告", "レポートが見つかりません" },
      { "The report is empty.", "Le rapport est vide.", "El informe está vacío.", "Отчёт пуст.", "报告为空。", "レポートが空です。" },
      { "(no report)", "(aucun rapport)", "(sin informe)", "(нет отчёта)", "(无报告)", "(レポートなし)" },


      // AI chat panel (editor and in-game)
      { "AI Assistant", "Assistant IA", "Asistente IA", "ИИ-помощник", "IA 助手", "IA アシスタント" },
      { "VPX assistant: analyse the table, suggest changes or write VBScript, then apply a reply to the runtime with Run script.",
         "Assistant VPX : analyse la table, propose des changements ou écrit du VBScript, puis applique une réponse au runtime avec Exécuter le script.",
         "Asistente VPX: analiza la mesa, propone cambios o escribe VBScript, y aplica una respuesta al runtime con Ejecutar script.",
         "Помощник VPX: анализирует стол, предлагает изменения или пишет VBScript, а затем применяет ответ в рантайме кнопкой «Выполнить скрипт».",
         "VPX 助手：分析桌面、提出修改建议或编写 VBScript，然后用「执行脚本」把回复应用到运行时。",
         "VPX アシスタント: テーブルを分析し、変更を提案し、VBScript を書きます。返信は「スクリプトを実行」でランタイムに適用できます。" },
      { "Attach the table context", "Attacher le contexte de la table", "Añadir el contexto de la mesa", "Приложить контекст стола", "附加桌面上下文", "テーブル情報を添付" },
      { "Attach the editor selection", "Attacher la sélection de l'éditeur", "Añadir la selección del editor", "Приложить выделение редактора", "附加编辑器所选内容", "エディタの選択を添付" },
      { "Analyse the table", "Analyser la table", "Analizar la mesa", "Проанализировать стол", "分析桌面", "テーブルを分析" },
      { "Copy the last reply (or the attached context)", "Copier la dernière réponse (ou le contexte attaché)", "Copiar la última respuesta (o el contexto adjunto)", "Скопировать последний ответ (или приложенный контекст)", "复制最后一条回复（或附加的上下文）", "最後の返信（または添付コンテキスト）をコピー" },
      { "Run the last reply as a table script", "Exécuter la dernière réponse comme script de table", "Ejecutar la última respuesta como script de la mesa", "Выполнить последний ответ как скрипт стола", "将最后一条回复作为桌面脚本执行", "最後の返信をテーブルスクリプトとして実行" },
      { "Clear the chat and the attached context", "Effacer le chat et le contexte attaché", "Borrar el chat y el contexto adjunto", "Очистить чат и приложенный контекст", "清空聊天和附加的上下文", "チャットと添付コンテキストを消去" },
      { "Attached context (%zu chars)", "Contexte attaché (%zu car.)", "Contexto adjunto (%zu car.)", "Приложенный контекст (%zu симв.)", "已附加的上下文（%zu 字符）", "添付コンテキスト（%zu 文字）" },
      { "You", "Vous", "Usted", "Вы", "您", "あなた" },
      { "Assistant", "Assistant", "Asistente", "Помощник", "助手", "アシスタント" },
      { "Error", "Erreur", "Error", "Ошибка", "错误", "エラー" },
      { "System", "Système", "Sistema", "Система", "系统", "システム" },
      { "Message the assistant…", "Message à l'assistant…", "Mensaje al asistente…", "Сообщение помощнику…", "给助手发消息…", "アシスタントへのメッセージ…" },
      { "Send", "Envoyer", "Enviar", "Отправить", "发送", "送信" },
      { "Enter sends, Shift+Enter starts a new line", "Entrée envoie, Maj+Entrée passe à la ligne", "Intro envía, Mayús+Intro añade una línea", "Enter отправляет, Shift+Enter — новая строка", "回车发送，Shift+回车换行", "Enter で送信、Shift+Enter で改行" },
      { "The assistant is writing…", "L'assistant écrit…", "El asistente está escribiendo…", "Помощник печатает…", "助手正在输入…", "アシスタントが入力中…" },
      { "The assistant is writing", "L'assistant écrit", "El asistente está escribiendo", "Помощник печатает", "助手正在输入", "アシスタントが入力中" },
      { "the field is disabled until the reply lands", "le champ reste désactivé jusqu'à la réponse", "el campo está desactivado hasta la respuesta", "поле недоступно до получения ответа", "收到回复前输入框不可用", "返信が届くまで入力欄は無効です" },
      { "Waiting for the reply…", "En attente de la réponse…", "Esperando la respuesta…", "Ожидание ответа…", "等待回复…", "返信を待っています…" },
      { "the answer arrives in the chat below", "la réponse arrive dans le chat ci-dessous", "la respuesta llega al chat de abajo", "ответ появится в чате ниже", "回复会显示在下方聊天中", "返信は下のチャットに表示されます" },
      { "Request in progress", "Requête en cours", "Petición en curso", "Запрос выполняется", "请求进行中", "リクエスト実行中" },
      { "characters sent", "caractères envoyés", "caracteres enviados", "символов отправлено", "已发送字符", "文字を送信済み" },
      { "automatic", "automatique", "automático", "автоматически", "自动", "自動" },
      { "Table context attached automatically (%zu characters, %zu lines): the assistant sees the metadata, the parts and the script.",
         "Contexte de la table joint automatiquement (%zu caractères, %zu lignes) : l'assistant voit les métadonnées, les éléments et le script.",
         "Contexto de la mesa añadido automáticamente (%zu caracteres, %zu líneas): el asistente ve los metadatos, los elementos y el script.",
         "Контекст стола приложен автоматически (%zu символов, %zu строк): помощник видит метаданные, элементы и скрипт.",
         "已自动附加桌面上下文（%zu 字符，%zu 行）：助手可以看到元数据、元素和脚本。",
         "テーブル情報を自動で添付しました（%zu 文字、%zu 行）: アシスタントはメタデータ、要素、スクリプトを参照できます。" },
      { "AI: table context attached", "IA : contexte de la table attaché", "IA: contexto de la mesa añadido", "ИИ: контекст стола приложен", "IA：已附加桌面上下文", "IA: テーブル情報を添付しました" },
      { "AI: table context already attached", "IA : contexte de la table déjà attaché", "IA: contexto de la mesa ya añadido", "ИИ: контекст стола уже приложен", "IA：已附加过桌面上下文", "IA: テーブル情報はすでに添付済みです" },
      { "AI: selection attached", "IA : sélection attachée", "IA: selección añadida", "ИИ: выделение приложено", "IA：已附加所选内容", "IA: 選択を添付しました" },
      { "AI: request already running…", "IA : requête déjà en cours…", "IA: ya hay una petición en curso…", "ИИ: запрос уже выполняется…", "IA：已有请求在进行中…", "IA: すでにリクエストを実行中です…" },
      { "AI: the reply is ready", "IA : la réponse est prête", "IA: la respuesta está lista", "ИИ: ответ готов", "IA：回复已就绪", "IA: 返信の準備ができました" },
      { "AI: the request failed", "IA : la requête a échoué", "IA: la petición ha fallado", "ИИ: запрос не выполнен", "IA：请求失败", "IA: リクエストに失敗しました" },
      { "AI: no reply to run", "IA : aucune réponse à exécuter", "IA: no hay respuesta que ejecutar", "ИИ: нет ответа для выполнения", "IA：没有可执行的回复", "IA: 実行できる返信がありません" },
      { "AI: no script interpreter (start the table in Play first)", "IA : interpréteur de script indisponible (lancer la table en Jeu d'abord)", "IA: intérprete de script no disponible (inicia la mesa en Juego primero)", "ИИ: интерпретатор скриптов недоступен (сначала запустите стол в игре)", "IA：脚本解释器不可用（请先在游戏中启动桌面）", "IA: スクリプトインタープリタがありません（先にテーブルをプレイしてください）" },
      { "AI: script executed", "IA : script exécuté", "IA: script ejecutado", "ИИ: скрипт выполнен", "IA：脚本已执行", "IA: スクリプトを実行しました" },
      { "AI: reply copied", "IA : réponse copiée", "IA: respuesta copiada", "ИИ: ответ скопирован", "IA：回复已复制", "IA: 返信をコピーしました" },
      { "Analyse this Visual Pinball table (max 6 concrete bullets).", "Analyse cette table Visual Pinball (max 6 puces concrètes).", "Analiza esta mesa de Visual Pinball (máx. 6 puntos concretos).", "Проанализируй этот стол Visual Pinball (не более 6 конкретных пунктов).", "分析这张 Visual Pinball 桌面（最多 6 条具体要点）。", "この Visual Pinball テーブルを分析してください（具体的な点を最大 6 個）。" },
      { "Suggest 5 concrete gameplay and layout improvements (no questions).", "Propose 5 améliorations concrètes de gameplay et de layout (sans questions).", "Propón 5 mejoras concretas de juego y diseño (sin preguntas).", "Предложи 5 конкретных улучшений геймплея и компоновки (без вопросов).", "提出 5 条具体的玩法和布局改进建议（不要提问）。", "ゲームプレイとレイアウトの具体的な改善を 5 つ提案してください（質問は不要）。" },

      // Shared buttons
      { "Reload", "Recharger", "Recargar", "Обновить", "重新加载", "再読み込み" },
      { "Close", "Fermer", "Cerrar", "Закрыть", "关闭", "閉じる" },
      { "Save", "Enregistrer", "Guardar", "Сохранить", "保存", "保存" },

      // IA Assistant: chat actions and connection preferences
      { "AI Assistant Preferences", "Préférences de l'assistant IA", "Preferencias del asistente IA", "Настройки ИИ-помощника", "IA 助手首选项", "IA アシスタント環境設定" },
      { "Connection used by the assistant for the next messages. The same settings drive the in-game page (F12 > Plugins > IA Assistant).",
         "Connexion utilisée par l'assistant pour les prochains messages. Les mêmes réglages pilotent la page en jeu (F12 > Plugins > Assistant IA).",
         "Conexión que usa el asistente para los próximos mensajes. Los mismos ajustes controlan la página en juego (F12 > Plugins > Asistente IA).",
         "Подключение, используемое помощником для следующих сообщений. Те же настройки управляют страницей в игре (F12 > Плагины > ИИ-помощник).",
         "助手用于后续消息的连接。同一设置也控制游戏内页面（F12 > 插件 > IA 助手）。",
         "アシスタントが次のメッセージに使う接続です。同じ設定がゲーム内ページ（F12 > プラグイン > IA アシスタント）を制御します。" },
      { "Connection", "Connexion", "Conexión", "Подключение", "连接", "接続" },
      { "Provider (Ollama, OpenAI-compatible server, hosted API…)", "Fournisseur (Ollama, serveur compatible OpenAI, API hébergée…)", "Proveedor (Ollama, servidor compatible con OpenAI, API alojada…)", "Провайдер (Ollama, сервер с OpenAI API, внешний API…)", "提供方（Ollama、OpenAI 兼容服务器、托管 API…）", "プロバイダー（Ollama、OpenAI 互換サーバー、ホスト型 API…）" },
      { "Endpoint (empty: the provider default)", "Point d'accès (vide : celui du fournisseur)", "Punto de acceso (vacío: el del proveedor)", "Адрес (пусто: по умолчанию для провайдера)", "端点（留空：使用提供方默认值）", "エンドポイント（空欄ならプロバイダーの既定値）" },
      { "API key (empty for a local server)", "Clé API (vide pour un serveur local)", "Clave API (vacía para un servidor local)", "Ключ API (пусто для локального сервера)", "API 密钥（本地服务器可留空）", "API キー（ローカルサーバーなら空欄）" },
      { "Show the key", "Afficher la clé", "Mostrar la clave", "Показать ключ", "显示密钥", "キーを表示" },
      { "Model", "Modèle", "Modelo", "Модель", "模型", "モデル" },
      { "List models", "Lister les modèles", "Listar modelos", "Список моделей", "列出模型", "モデル一覧" },
      { "Models found on the endpoint", "Modèles trouvés sur le point d'accès", "Modelos encontrados en el punto de acceso", "Модели на этом адресе", "端点上的模型", "エンドポイントのモデル" },
      { "Generation", "Génération", "Generación", "Генерация", "生成", "生成" },
      { "Temperature", "Température", "Temperatura", "Температура", "温度", "温度" },
      { "Max tokens", "Jetons max", "Tokens máx.", "Макс. токенов", "最大令牌数", "最大トークン数" },
      { "Timeout (s)", "Délai (s)", "Tiempo límite (s)", "Таймаут (с)", "超时（秒）", "タイムアウト（秒）" },
      { "Also look for local AI servers", "Chercher aussi les serveurs IA locaux", "Buscar también servidores IA locales", "Также искать локальные ИИ-серверы", "同时查找本地 AI 服务器", "ローカル AI サーバーも探す" },
      { "Profiles", "Profils", "Perfiles", "Профили", "配置文件", "プロファイル" },
      { "Profile name (a new name creates a profile)", "Nom du profil (un nouveau nom crée un profil)", "Nombre del perfil (un nombre nuevo crea un perfil)", "Имя профиля (новое имя создаёт профиль)", "配置名称（新名称会创建配置）", "プロファイル名（新しい名前で作成）" },
      { "the next message uses this connection", "le prochain message utilise cette connexion", "el próximo mensaje usa esta conexión", "следующее сообщение использует это подключение", "下一条消息将使用此连接", "次のメッセージはこの接続を使います" },
      { "Unable to write the configuration file", "Impossible d'écrire le fichier de configuration", "No se puede escribir el archivo de configuración", "Не удалось записать файл настроек", "无法写入配置文件", "設定ファイルに書き込めません" },
      { "Profile loaded", "Profil chargé", "Perfil cargado", "Профиль загружен", "已加载配置", "プロファイルを読み込みました" },
      { "Looking for the available models…", "Recherche des modèles disponibles…", "Buscando los modelos disponibles…", "Поиск доступных моделей…", "正在查找可用模型…", "利用可能なモデルを検索中…" },
      { "AI: preferences saved", "IA : préférences enregistrées", "IA: preferencias guardadas", "ИИ: настройки сохранены", "IA：首选项已保存", "IA: 設定を保存しました" },
      { "AI: could not save the preferences", "IA : impossible d'enregistrer les préférences", "IA: no se pudieron guardar las preferencias", "ИИ: не удалось сохранить настройки", "IA：无法保存首选项", "IA: 設定を保存できませんでした" },
      { "Apply the json actions of the last reply to the table (info, script, parts, settings)",
         "Appliquer à la table les actions json de la dernière réponse (infos, script, éléments, réglages)",
         "Aplicar a la mesa las acciones json de la última respuesta (info, script, elementos, ajustes)",
         "Применить к столу json-действия последнего ответа (информация, скрипт, элементы, настройки)",
         "把上一条回复中的 json 操作应用到桌面（信息、脚本、元素、设置）",
         "最後の返信の json アクションをテーブルに適用（情報・スクリプト・要素・設定）" },
      { "AI: no reply to apply", "IA : aucune réponse à appliquer", "IA: no hay respuesta que aplicar", "ИИ: нет ответа для применения", "IA：没有可应用的回复", "IA: 適用できる返信がありません" },
      { "AI: no action block in the last reply", "IA : aucun bloc d'actions dans la dernière réponse", "IA: no hay bloque de acciones en la última respuesta", "ИИ: в последнем ответе нет блока действий", "IA：上一条回复中没有操作块", "IA: 最後の返信にアクションブロックがありません" },
      { "AI: the action block is not an action list", "IA : le bloc d'actions n'est pas une liste d'actions", "IA: el bloque de acciones no es una lista", "ИИ: блок действий не является списком", "IA：操作块不是操作列表", "IA: アクションブロックがリストではありません" },
      { "AI: no table open", "IA : aucune table ouverte", "IA: no hay mesa abierta", "ИИ: стол не открыт", "IA：未打开桌面", "IA: テーブルが開かれていません" },
      { "AI: the table is locked", "IA : la table est verrouillée", "IA: la mesa está bloqueada", "ИИ: стол заблокирован", "IA：桌面已锁定", "IA: テーブルはロックされています" },
      { "Actions applied:", "Actions appliquées :", "Acciones aplicadas:", "Применено действий:", "已应用操作：", "適用したアクション:" },
      { "Errors:", "Erreurs :", "Errores:", "Ошибки:", "错误：", "エラー:" },
      { "AI: table updated", "IA : table mise à jour", "IA: mesa actualizada", "ИИ: стол обновлён", "IA：桌面已更新", "IA: テーブルを更新しました" },
      { "AI: no action applied", "IA : aucune action appliquée", "IA: ninguna acción aplicada", "ИИ: ни одно действие не применено", "IA：未应用任何操作", "IA: アクションは適用されませんでした" },
   };

   const Entry *FindEntry(const char *english)
   {
      if (english == nullptr)
         return nullptr;
      for (const Entry &entry : s_entries)
         if (std::strcmp(entry.en, english) == 0)
            return &entry;
      return nullptr;
   }

   int LanguageIndex(const Language language)
   {
      const int index = static_cast<int>(language);
      return (index >= 0 && index < LanguageCount) ? index : 0;
   }

   // Current language, initialized from the application settings on first use
   Language &MutableLanguage()
   {
      static Language language = static_cast<Language>(LanguageIndex(static_cast<Language>(g_settingsService.GetAppSettings().GetEditor_Language())));
      return language;
   }

} // namespace

Language GetLanguage() { return MutableLanguage(); }

void SetLanguage(const Language language)
{
   const Language effective = static_cast<Language>(LanguageIndex(language));
   MutableLanguage() = effective;
   g_settingsService.GetAppSettings().SetEditor_Language(static_cast<int>(effective), false);
}

void LoadFromSettings()
{
   MutableLanguage() = static_cast<Language>(LanguageIndex(static_cast<Language>(g_settingsService.GetAppSettings().GetEditor_Language())));
}

const char *LanguageName(const Language language)
{
   switch (LanguageIndex(language))
   {
   case 1: return "Français";
   case 2: return "Español";
   case 3: return "Русский";
   case 4: return "中文";
   case 5: return "日本語";
   default: return "English";
   }
}

const char *LanguageCode(const Language language)
{
   switch (LanguageIndex(language))
   {
   case 1: return "fr";
   case 2: return "es";
   case 3: return "ru";
   case 4: return "zh";
   case 5: return "ja";
   default: return "en";
   }
}

bool NeedsCJK(const Language language)
{
   const int index = LanguageIndex(language);
   return index == 4 || index == 5;
}

const char *Tr(const char *english)
{
   const Entry *const entry = FindEntry(english);
   if (entry == nullptr)
      return english != nullptr ? english : "";
   const char *translated = nullptr;
   switch (LanguageIndex(GetLanguage()))
   {
   case 1: translated = entry->fr; break;
   case 2: translated = entry->es; break;
   case 3: translated = entry->ru; break;
   case 4: translated = entry->zh; break;
   case 5: translated = entry->ja; break;
   default: break;
   }
   return (translated != nullptr && translated[0] != '\0') ? translated : entry->en;
}

std::string TrIcon(const char *icon, const char *english)
{
   if (icon == nullptr || icon[0] == '\0')
      return Tr(english);
   return std::string(icon) + " " + Tr(english);
}

std::string TrId(const char *english, const char *id)
{
   return std::string(Tr(english)) + "###" + id;
}

} // namespace VPX::I18n
