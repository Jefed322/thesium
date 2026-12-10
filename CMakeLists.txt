cmake_minimum_required(VERSION 3.25)
project(PaperStudio VERSION 6.1.6 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_AUTOUIC ON)

# Qt 6：Widgets 为主，Pdf 用于预览，Network 用于在线检索，Sql 用于本地库
find_package(Qt6 6.5 REQUIRED COMPONENTS Core Widgets Pdf Network Sql Concurrent WebSockets PrintSupport)
# QJSEngine 属 QtQml；citeproc-js 因 CPAL/AGPL 许可需法务门禁，默认不启用。
option(PAPERSTUDIO_ENABLE_QJSENGINE "Enable optional QJSEngine CSL backend" OFF)
if(PAPERSTUDIO_ENABLE_QJSENGINE)
    find_package(Qt6 6.5 REQUIRED COMPONENTS Qml)
endif()
qt_standard_project_setup()

# ---------------- 核心文档模型库（纯逻辑，可独立单测） ----------------
set(CORE_SOURCES
    src/core/AstNode.cpp
    src/core/SourceMap.cpp
    src/core/IncrementalParser.cpp
    src/core/DocumentModel.cpp
    src/core/NodeEditor.cpp
    src/core/BiProjectionController.cpp
    src/core/CommandStack.cpp
    src/core/FormatCommands.cpp
    src/core/TextDiff.cpp
    src/core/TextMerge.cpp
    src/core/TextStatistics.cpp
    src/core/CrdtDocument.cpp
    src/core/StructureNode.cpp
    src/core/StructureTree.cpp
    src/core/StructureConverter.cpp
    src/core/StructureCommands.cpp
    src/core/TableCellEdit.cpp
    src/core/RevisionModel.cpp
    src/core/SpellCheckService.cpp
    src/core/PageLayoutEngine.cpp
    src/core/RevisionLayer.cpp
    src/core/RevisionCodec.cpp
    src/core/TableAst.cpp
    src/core/MathAst.cpp
    src/core/WizardData.cpp
    src/core/XlsxReader.cpp
)
add_library(paper_core STATIC ${CORE_SOURCES})
target_include_directories(paper_core PUBLIC src/core)
target_link_libraries(paper_core PUBLIC Qt6::Core Qt6::Gui)
# XlsxReader 使用 Qt 内置 QZipReader（私有头文件，符号从 Qt6Core 导出）
target_link_libraries(paper_core PRIVATE Qt6::CorePrivate)

# ---------------- 任务 / 多文档工作区（v5.6） ----------------
add_library(paper_task STATIC
    src/task/TaskStore.cpp
    src/task/WorkspaceState.cpp
    src/task/DocumentSession.cpp
    src/task/SessionRegistry.cpp
)
target_include_directories(paper_task PUBLIC src/task src/core)
target_link_libraries(paper_task PUBLIC paper_core Qt6::Core Qt6::Sql)

# ---------------- 编辑视图库 ----------------
set(EDITOR_SOURCES
    src/editor/SourceEditor.cpp
    src/editor/VisualEditor.cpp
    src/editor/LatexFragmentObject.cpp
    src/editor/EditorCommands.cpp
    src/editor/FormatPainter.cpp
    src/editor/FindReplaceHelper.cpp
    src/editor/LatexCompleter.cpp
    src/editor/CodeFolding.cpp
    src/editor/LiveLinter.cpp
    src/editor/EditorInteraction.cpp
    src/editor/MacroEngine.cpp
    src/editor/SnippetManager.cpp
)
add_library(paper_editor STATIC ${EDITOR_SOURCES})
target_include_directories(paper_editor PUBLIC src/editor src)
target_link_libraries(paper_editor PUBLIC paper_core paper_theme Qt6::Widgets)

# ---------------- 编译与预览库（S2） ----------------
set(COMPILE_SOURCES
    src/compile/CompileService.cpp
    src/compile/CompileIssueAdvisor.cpp
    src/compile/CompileSymbolMap.cpp
    src/compile/UnicodeMathNormalizer.cpp
    src/compile/CompileSession.cpp
    src/compile/SyncTexParser.cpp
    src/compile/CompileCache.cpp
    src/compile/EngineProfile.cpp
    src/compile/EngineCheck.cpp
)
add_library(paper_compile STATIC ${COMPILE_SOURCES})
target_include_directories(paper_compile PUBLIC src/compile)
target_link_libraries(paper_compile PUBLIC Qt6::Core Qt6::Concurrent Qt6::Network)
# 6.1: 编辑器实时诊断复用编译建议文案
target_link_libraries(paper_editor PUBLIC paper_compile)

set(PREVIEW_SOURCES
    src/preview/PdfPreview.cpp
    src/preview/PdfPageWidget.cpp
)
add_library(paper_preview STATIC ${PREVIEW_SOURCES})
target_include_directories(paper_preview PUBLIC src/preview src)
target_link_libraries(paper_preview PUBLIC paper_compile Qt6::Widgets Qt6::Pdf)

# ---------------- 文献模块（S3） ----------------
set(BIB_SOURCES
    src/bibliography/BibEntry.cpp
    src/bibliography/BibParser.cpp
    src/bibliography/CitationKeyGenerator.cpp
    src/bibliography/LocalLibrary.cpp
    src/bibliography/LibraryManager.cpp
    src/bibliography/ZoteroConnector.cpp
    src/bibliography/CitationService.cpp
    src/bibliography/CitationFormatter.cpp
    src/bibliography/CitationMetadataCompleter.cpp
    src/bibliography/SeedLibrary.cpp
    src/bibliography/online/SearchAdapter.cpp
    src/bibliography/online/OnlineAdapters.cpp
    src/bibliography/ReferenceImporter.cpp
    src/bibliography/LibraryGroups.cpp
    src/bibliography/DuplicateFinder.cpp
    src/bibliography/ImportFilter.cpp
    src/bibliography/ReferenceExporter.cpp
    src/bibliography/PdfTextIndex.cpp
    src/bibliography/FullTextLocator.cpp
    src/bibliography/csl/CslJsonMapper.cpp
    src/bibliography/csl/CslStyleRepository.cpp
    src/bibliography/csl/CslBblGenerator.cpp
    src/bibliography/csl/CslEngine.cpp
    src/bibliography/LibraryQuery.cpp
    src/bibliography/SmartGroup.cpp
    src/bibliography/BibSync.cpp
    src/bibliography/BibValidator.cpp
)
add_library(paper_bib STATIC ${BIB_SOURCES})
target_include_directories(paper_bib PUBLIC src/bibliography src/bibliography/online src/bibliography/csl)
target_link_libraries(paper_bib PUBLIC Qt6::Core Qt6::Network Qt6::Sql)
if(PAPERSTUDIO_ENABLE_QJSENGINE)
    target_compile_definitions(paper_bib PUBLIC PAPERSTUDIO_ENABLE_QJSENGINE)
    target_link_libraries(paper_bib PUBLIC Qt6::Qml)
endif()

# ---------------- 保真渲染分档（v5.6） ----------------
add_library(paper_render STATIC
    src/render/WordRenderService.cpp
    src/render/LibreOfficeRenderService.cpp
)
target_include_directories(paper_render PUBLIC src/render)
target_link_libraries(paper_render PUBLIC Qt6::Core)

# ---------------- 主题系统（v6.1.6 亮/暗双主题） ----------------
add_library(paper_theme STATIC src/ui/Theme.cpp)
target_include_directories(paper_theme PUBLIC src/ui src)
target_link_libraries(paper_theme PUBLIC Qt6::Core Qt6::Gui Qt6::Widgets)

# ---------------- UI 面板（MVP） ----------------
set(UI_SOURCES
    src/ui/AppSettings.cpp
    src/ui/BibliographyPanel.cpp
    src/ui/BibToolsDialog.cpp
    src/ui/CitationCard.cpp
    src/ui/CitationFixDialog.cpp
    src/ui/NodeEditDialog.cpp
    src/ui/SettingsDialog.cpp
    src/ui/VersionHistoryDialog.cpp
    src/ui/RibbonBar.cpp
    src/ui/PaperPageWidget.cpp
    src/ui/PageCanvasHost.cpp
    src/ui/FindReplaceBar.cpp
    src/ui/CrossRefDialog.cpp
    src/ui/TableCellDialog.cpp
    src/ui/RevisionDialog.cpp
    src/ui/TaskBoardWidget.cpp
    src/ui/WorkspaceWidget.cpp
    src/ui/TableCanvasWidget.cpp
    src/ui/FormulaEditorDialog.cpp
    src/ui/TemplateStyleDialog.cpp
    src/ui/CollaborationPanelDialog.cpp
    src/ui/BibGroupTree.cpp
    src/ui/BibEntryEditDialog.cpp
    src/ui/DuplicateDialog.cpp
    src/ui/ImportCenterDialog.cpp
    src/ui/ExportCenterDialog.cpp
    src/ui/StyleManagerDialog.cpp
    src/ui/SymbolPanel.cpp
    src/ui/CommandWizardDialog.cpp
    src/ui/KeymapDialog.cpp
    src/ui/WelcomePage.cpp
    src/ui/EngineCheckDialog.cpp
)
add_library(paper_ui STATIC ${UI_SOURCES})
target_include_directories(paper_ui PUBLIC src/ui src/task)
target_link_libraries(paper_ui PUBLIC paper_core paper_theme paper_bib paper_task paper_persist paper_editor Qt6::Widgets Qt6::Concurrent)

# ---------------- Pandoc 文件互转（v5.3） ----------------
add_library(paper_convert STATIC
    src/convert/PandocConverter.cpp
    src/convert/LossReport.cpp
    src/convert/DocxImportPipeline.cpp
    src/convert/StructureWriter.cpp
    src/convert/TemplateLibrary.cpp
    src/convert/StyleManager.cpp
    src/convert/DocxRevisionBridge.cpp
    src/convert/SubmissionPackager.cpp
)
target_include_directories(paper_convert PUBLIC src/convert src/core)
target_link_libraries(paper_convert PUBLIC paper_core Qt6::Core)
# UI 的模板/样式对话框复用转换库的数据类型。
target_link_libraries(paper_ui PUBLIC paper_convert)

# ---------------- 双 UI 外壳（v5.3） ----------------
add_library(paper_shell STATIC
    src/shell/ModeHost.cpp
    src/shell/ChapterOutline.cpp
    src/shell/CompileLogPanel.cpp
    src/shell/IssueAdviceDialog.cpp
    src/shell/WordModeShell.cpp
    src/shell/LatexModeShell.cpp
    src/shell/SourcePdfSyncController.cpp
    src/shell/DocumentEditorHost.cpp
)
target_include_directories(paper_shell PUBLIC src/shell src/task src/preview)
target_link_libraries(paper_shell PUBLIC paper_ui paper_core paper_editor paper_compile paper_preview paper_task Qt6::Widgets Qt6::Pdf)

# ---------------- 会话持久化（v2.1）与版本历史（v3.0） ----------------
add_library(paper_persist STATIC
    src/app/SessionStore.cpp
    src/app/VersionStore.cpp
)
target_include_directories(paper_persist PUBLIC src/app src/core)
target_link_libraries(paper_persist PUBLIC Qt6::Core)

# ---------------- 同步 / 协作接口（v3.0） ----------------
add_library(paper_sync STATIC
    src/sync/SyncManager.cpp
    src/sync/LocalSyncProvider.cpp
    src/sync/HttpSyncSupport.cpp
    src/sync/WebDAVSyncProvider.cpp
    src/sync/S3SyncProvider.cpp
    src/sync/HttpCollaborationProvider.cpp
    src/sync/WebSocketCollaborationProvider.cpp
)
target_include_directories(paper_sync PUBLIC src/sync)
target_link_libraries(paper_sync PUBLIC paper_core Qt6::Core Qt6::Gui Qt6::Network Qt6::WebSockets)

# ---------------- 自动更新（v4.0） ----------------
add_library(paper_update STATIC
    src/update/UpdateChecker.cpp
)
target_include_directories(paper_update PUBLIC src/update)
target_link_libraries(paper_update PUBLIC paper_sync Qt6::Core Qt6::Network)

# ---------------- 主程序 ----------------
qt_add_executable(PaperStudio WIN32
    src/app/main.cpp
    src/app/MainWindow.cpp
    resources/resources.qrc
    resources/icons/appicon.rc
)
# 展示名为 Thesium；CMake target 名保留以兼容构建脚本与 CI
set_target_properties(PaperStudio PROPERTIES OUTPUT_NAME Thesium)
if(APPLE)
  # macOS 打包脚本依赖 .app bundle；仅 Windows 的 WIN32 属性不会生成它。
  set_target_properties(PaperStudio PROPERTIES
      MACOSX_BUNDLE TRUE
      MACOSX_BUNDLE_GUI_IDENTIFIER "com.thesium.editor"
      MACOSX_BUNDLE_BUNDLE_NAME "Thesium")
endif()
target_include_directories(PaperStudio PRIVATE src src/shell)
target_link_libraries(PaperStudio PRIVATE paper_core paper_editor paper_compile paper_preview paper_bib paper_ui paper_shell paper_persist paper_sync paper_update paper_task paper_render
    Qt6::Widgets Qt6::Pdf Qt6::Network Qt6::Sql Qt6::Concurrent Qt6::PrintSupport)
target_link_libraries(PaperStudio PRIVATE paper_convert)
# 版本号单一来源：CMake 的 PROJECT_VERSION → 编译期常量 → QCoreApplication::applicationVersion()
target_compile_definitions(PaperStudio PRIVATE THESIUM_VERSION="${PROJECT_VERSION}")

# ---------------- v4.1 真实联调验证工具 ----------------
qt_add_executable(paperstudio_verify tools/verify/main.cpp)
set_target_properties(paperstudio_verify PROPERTIES WIN32_EXECUTABLE FALSE)
target_include_directories(paperstudio_verify PRIVATE src/sync src/update)
target_link_libraries(paperstudio_verify PRIVATE paper_sync paper_update Qt6::Core Qt6::Network)

# ---------------- 功能演示素材捕获工具（离屏渲染真实组件，非产品依赖） ----------------
qt_add_executable(demo_capture2
    tools/demo_capture/main.cpp
    src/app/MainWindow.cpp
    resources/resources.qrc
)
set_target_properties(demo_capture2 PROPERTIES WIN32_EXECUTABLE FALSE)
target_include_directories(demo_capture2 PRIVATE src src/shell)
target_link_libraries(demo_capture2 PRIVATE paper_core paper_editor paper_compile paper_preview paper_bib paper_ui paper_shell paper_persist paper_sync paper_update paper_task paper_render
    Qt6::Widgets Qt6::Pdf Qt6::Network Qt6::Sql Qt6::Concurrent Qt6::PrintSupport)
target_link_libraries(demo_capture2 PRIVATE paper_convert)

# ---------------- 命令向导真实组件截图工具（非产品依赖） ----------------
qt_add_executable(wizard_capture tools/wizard_capture/main.cpp)
set_target_properties(wizard_capture PROPERTIES WIN32_EXECUTABLE FALSE)
target_include_directories(wizard_capture PRIVATE src src/core src/ui)
target_link_libraries(wizard_capture PRIVATE paper_core paper_ui Qt6::Widgets)

# ---------------- 测试 ----------------
include(CTest)
if(BUILD_TESTING)
    find_package(Qt6 REQUIRED COMPONENTS Test)
    qt_add_executable(test_sourcemap tests/unit/test_sourcemap.cpp)
    target_link_libraries(test_sourcemap PRIVATE paper_core Qt6::Test)
    add_test(NAME sourcemap COMMAND test_sourcemap)

    qt_add_executable(test_roundtrip tests/unit/test_roundtrip.cpp)
    target_link_libraries(test_roundtrip PRIVATE paper_core Qt6::Test)
    add_test(NAME roundtrip COMMAND test_roundtrip)

    qt_add_executable(test_structure tests/unit/test_structure.cpp)
    target_link_libraries(test_structure PRIVATE paper_core Qt6::Test)
    add_test(NAME structure COMMAND test_structure)

    qt_add_executable(test_s1 tests/unit/test_s1.cpp)
    target_link_libraries(test_s1 PRIVATE paper_core Qt6::Test)
    add_test(NAME s1 COMMAND test_s1)

    qt_add_executable(test_v55 tests/unit/test_v55.cpp resources/resources.qrc)
    target_include_directories(test_v55 PRIVATE src src/core)
    target_link_libraries(test_v55 PRIVATE paper_core paper_ui Qt6::Test Qt6::Widgets)
    add_test(NAME v55 COMMAND test_v55)

    qt_add_executable(test_v51_visual tests/unit/test_v51_visual.cpp resources/resources.qrc)
    target_link_libraries(test_v51_visual PRIVATE paper_core Qt6::Test Qt6::Gui)
    add_test(NAME v51_visual COMMAND test_v51_visual)

    qt_add_executable(test_s2 tests/unit/test_s2.cpp)
    target_link_libraries(test_s2 PRIVATE paper_compile Qt6::Test)
    add_test(NAME s2 COMMAND test_s2)

    qt_add_executable(test_bib tests/unit/test_bib.cpp)
    target_include_directories(test_bib PRIVATE src src/bibliography src/bibliography/online)
    target_link_libraries(test_bib PRIVATE paper_bib Qt6::Test)
    add_test(NAME bib COMMAND test_bib)

    qt_add_executable(test_bib_manage tests/unit/test_bib_manage.cpp)
    target_include_directories(test_bib_manage PRIVATE src src/bibliography src/bibliography/online)
    target_link_libraries(test_bib_manage PRIVATE paper_bib Qt6::Test)
    add_test(NAME bib_manage COMMAND test_bib_manage)

    qt_add_executable(test_mvp tests/unit/test_mvp.cpp)
    target_include_directories(test_mvp PRIVATE src src/bibliography src/bibliography/online)
    target_link_libraries(test_mvp PRIVATE paper_compile paper_bib Qt6::Test)
    add_test(NAME mvp COMMAND test_mvp)

    qt_add_executable(test_v1 tests/unit/test_v1.cpp)
    target_include_directories(test_v1 PRIVATE src src/ui src/bibliography src/bibliography/online)
    target_link_libraries(test_v1 PRIVATE paper_ui paper_bib Qt6::Test)
    add_test(NAME v1 COMMAND test_v1)

    qt_add_executable(test_format tests/unit/test_format.cpp)
    target_include_directories(test_format PRIVATE src src/core)
    target_link_libraries(test_format PRIVATE paper_core Qt6::Test)
    add_test(NAME format COMMAND test_format)

    qt_add_executable(test_layout tests/unit/test_layout.cpp)
    target_include_directories(test_layout PRIVATE src src/ui)
    target_link_libraries(test_layout PRIVATE paper_ui Qt6::Test Qt6::Widgets)
    add_test(NAME layout COMMAND test_layout)

    qt_add_executable(test_v2 tests/unit/test_v2.cpp)
    target_include_directories(test_v2 PRIVATE src src/core)
    target_link_libraries(test_v2 PRIVATE paper_core Qt6::Test)
    add_test(NAME v2 COMMAND test_v2)

    qt_add_executable(test_v2_gui tests/unit/test_v2_gui.cpp)
    target_include_directories(test_v2_gui PRIVATE src src/core src/editor src/ui)
    target_link_libraries(test_v2_gui PRIVATE paper_core paper_editor paper_ui
        Qt6::Test Qt6::Widgets)
    add_test(NAME v2_gui COMMAND test_v2_gui)

    qt_add_executable(test_v21 tests/unit/test_v21.cpp)
    target_include_directories(test_v21 PRIVATE src src/ui src/app src/bibliography)
    target_link_libraries(test_v21 PRIVATE paper_ui paper_bib paper_persist Qt6::Test)
    add_test(NAME v21 COMMAND test_v21)

    qt_add_executable(test_v21_gui tests/unit/test_v21_gui.cpp)
    target_include_directories(test_v21_gui PRIVATE src src/core src/editor)
    target_link_libraries(test_v21_gui PRIVATE paper_core paper_editor
        Qt6::Test Qt6::Widgets)
    add_test(NAME v21_gui COMMAND test_v21_gui)

    qt_add_executable(test_v3 tests/unit/test_v3.cpp)
    target_include_directories(test_v3 PRIVATE src src/core src/app src/ui src/sync)
    target_link_libraries(test_v3 PRIVATE paper_core paper_persist paper_sync paper_ui
        Qt6::Test Qt6::Widgets)
    add_test(NAME v3 COMMAND test_v3)

    qt_add_executable(test_v4_sync tests/unit/test_v4_sync.cpp)
    target_include_directories(test_v4_sync PRIVATE src src/sync)
    target_link_libraries(test_v4_sync PRIVATE paper_sync Qt6::Test Qt6::Network)
    add_test(NAME v4_sync COMMAND test_v4_sync)

    qt_add_executable(test_v4_collab tests/unit/test_v4_collab.cpp)
    target_include_directories(test_v4_collab PRIVATE src src/core src/sync)
    target_link_libraries(test_v4_collab PRIVATE paper_core paper_sync Qt6::Test Qt6::Network)
    add_test(NAME v4_collab COMMAND test_v4_collab)

    qt_add_executable(test_v4_version tests/unit/test_v4_version.cpp)
    target_include_directories(test_v4_version PRIVATE src src/core src/app src/ui)
    target_link_libraries(test_v4_version PRIVATE paper_core paper_persist paper_ui
        Qt6::Test Qt6::Widgets)
    add_test(NAME v4_version COMMAND test_v4_version)

    qt_add_executable(test_v4_update tests/unit/test_v4_update.cpp)
    target_include_directories(test_v4_update PRIVATE src src/sync src/update)
    target_link_libraries(test_v4_update PRIVATE paper_update Qt6::Test Qt6::Network)
    add_test(NAME v4_update COMMAND test_v4_update)

    qt_add_executable(test_v5_websocket tests/unit/test_v5_websocket.cpp)
    target_include_directories(test_v5_websocket PRIVATE src src/core src/sync)
    target_link_libraries(test_v5_websocket PRIVATE paper_core paper_sync
        Qt6::Test Qt6::Network Qt6::WebSockets Qt6::Widgets)
    add_test(NAME v5_websocket COMMAND test_v5_websocket)

    qt_add_executable(test_v6_visual_citation tests/unit/test_v6_visual_citation.cpp)
    target_include_directories(test_v6_visual_citation PRIVATE
        src src/editor src/core src/bibliography)
    target_link_libraries(test_v6_visual_citation PRIVATE
        paper_editor paper_core paper_bib Qt6::Test Qt6::Widgets)
    add_test(NAME v6_visual_citation COMMAND test_v6_visual_citation)
    set_tests_properties(v6_visual_citation PROPERTIES
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

    qt_add_executable(test_v5_compile_panel tests/unit/test_v5_compile_panel.cpp)
    target_include_directories(test_v5_compile_panel PRIVATE src src/shell src/compile)
    target_link_libraries(test_v5_compile_panel PRIVATE paper_shell paper_compile paper_ui paper_sync
        Qt6::Test Qt6::Widgets Qt6::Network)
    add_test(NAME v5_compile_panel COMMAND test_v5_compile_panel)

    qt_add_executable(test_v5_submission tests/unit/test_v5_submission.cpp)
    target_include_directories(test_v5_submission PRIVATE src src/convert)
    target_link_libraries(test_v5_submission PRIVATE paper_convert Qt6::Test)
    add_test(NAME v5_submission COMMAND test_v5_submission)

    qt_add_executable(test_ribbon_gui tests/unit/test_ribbon_gui.cpp)
    target_include_directories(test_ribbon_gui PRIVATE src src/ui)
    target_link_libraries(test_ribbon_gui PRIVATE paper_ui Qt6::Test Qt6::Widgets)
    add_test(NAME ribbon_gui COMMAND test_ribbon_gui)

    qt_add_executable(test_paper_page_gui tests/unit/test_paper_page_gui.cpp)
    target_include_directories(test_paper_page_gui PRIVATE src src/core src/editor src/ui)
    target_link_libraries(test_paper_page_gui PRIVATE paper_core paper_editor paper_ui
        Qt6::Test Qt6::Widgets)
    add_test(NAME paper_page_gui COMMAND test_paper_page_gui)

    qt_add_executable(test_pandoc tests/unit/test_pandoc.cpp)
    target_include_directories(test_pandoc PRIVATE src src/ui src/convert)
    target_link_libraries(test_pandoc PRIVATE paper_convert paper_ui Qt6::Test)
    add_test(NAME pandoc COMMAND test_pandoc)

    qt_add_executable(test_shell_gui tests/unit/test_shell_gui.cpp)
    target_include_directories(test_shell_gui PRIVATE src src/core src/editor src/ui src/shell)
    target_link_libraries(test_shell_gui PRIVATE paper_shell paper_core paper_editor paper_ui
        Qt6::Test Qt6::Widgets)
    add_test(NAME shell_gui COMMAND test_shell_gui)

    # 6.1.2：主窗口菜单结构回归（新建 / 剪贴板 / 查找替换 / 重置布局 / 完整版本号）
    qt_add_executable(test_mainwindow_menu
        tests/unit/test_mainwindow_menu.cpp
        src/app/MainWindow.cpp
        resources/resources.qrc
    )
    set_target_properties(test_mainwindow_menu PROPERTIES WIN32_EXECUTABLE FALSE)
    target_include_directories(test_mainwindow_menu PRIVATE src src/shell)
    target_link_libraries(test_mainwindow_menu PRIVATE paper_core paper_editor paper_compile
        paper_preview paper_bib paper_ui paper_shell paper_persist paper_sync paper_update
        paper_task paper_render paper_convert
        Qt6::Test Qt6::Widgets Qt6::Pdf Qt6::Network Qt6::Sql Qt6::Concurrent Qt6::PrintSupport)
    add_test(NAME mainwindow_menu COMMAND test_mainwindow_menu)

    qt_add_executable(test_pdf_continuous_gui tests/unit/test_pdf_continuous_gui.cpp)
    target_include_directories(test_pdf_continuous_gui PRIVATE src src/preview src/compile src/ui)
    target_link_libraries(test_pdf_continuous_gui PRIVATE paper_preview paper_compile
        Qt6::Test Qt6::Widgets Qt6::Pdf)
    add_test(NAME pdf_continuous_gui COMMAND test_pdf_continuous_gui)

    qt_add_executable(test_preview_page_check tests/unit/test_preview_page_check.cpp)
    target_include_directories(test_preview_page_check PRIVATE src src/preview src/ui)
    target_link_libraries(test_preview_page_check PRIVATE paper_preview
        Qt6::Test Qt6::Widgets Qt6::Pdf)
    add_test(NAME preview_page_check COMMAND test_preview_page_check)

    qt_add_executable(test_compile_issue_advice tests/unit/test_compile_issue_advice.cpp)
    target_include_directories(test_compile_issue_advice PRIVATE src src/compile src/shell)
    target_link_libraries(test_compile_issue_advice PRIVATE paper_compile paper_shell
        Qt6::Test Qt6::Widgets)
    add_test(NAME compile_issue_advice COMMAND test_compile_issue_advice)

    qt_add_executable(test_compile_completion tests/unit/test_compile_completion.cpp)
    target_include_directories(test_compile_completion PRIVATE src src/compile)
    target_link_libraries(test_compile_completion PRIVATE paper_compile Qt6::Test)
    add_test(NAME compile_completion COMMAND test_compile_completion)

    qt_add_executable(test_bib_detail_gui tests/unit/test_bib_detail_gui.cpp)
    target_include_directories(test_bib_detail_gui PRIVATE src src/ui src/bibliography)
    target_link_libraries(test_bib_detail_gui PRIVATE paper_ui paper_bib
        Qt6::Test Qt6::Widgets)
    add_test(NAME bib_detail_gui COMMAND test_bib_detail_gui)

    qt_add_executable(test_bib_tools_gui tests/unit/test_bib_tools_gui.cpp)
    target_include_directories(test_bib_tools_gui PRIVATE src src/ui src/bibliography)
    target_link_libraries(test_bib_tools_gui PRIVATE paper_ui paper_bib
        Qt6::Test Qt6::Widgets)
    add_test(NAME bib_tools_gui COMMAND test_bib_tools_gui)

    qt_add_executable(test_lib_meta_v2 tests/unit/test_lib_meta_v2.cpp)
    target_include_directories(test_lib_meta_v2 PRIVATE src/bibliography)
    target_link_libraries(test_lib_meta_v2 PRIVATE paper_bib Qt6::Test Qt6::Core)
    add_test(NAME lib_meta_v2 COMMAND test_lib_meta_v2)

    qt_add_executable(test_import_filters tests/unit/test_import_filters.cpp)
    target_include_directories(test_import_filters PRIVATE src/bibliography)
    target_link_libraries(test_import_filters PRIVATE paper_bib Qt6::Test Qt6::Core)
    add_test(NAME import_filters COMMAND test_import_filters)

    qt_add_executable(test_lib_manager_gui tests/unit/test_lib_manager_gui.cpp)
    target_include_directories(test_lib_manager_gui PRIVATE src src/ui src/bibliography)
    target_link_libraries(test_lib_manager_gui PRIVATE paper_ui paper_bib
        Qt6::Test Qt6::Widgets)
    add_test(NAME lib_manager_gui COMMAND test_lib_manager_gui)

    qt_add_executable(test_pdf_fulltext tests/unit/test_pdf_fulltext.cpp)
    target_include_directories(test_pdf_fulltext PRIVATE src/bibliography src/bibliography/online)
    target_link_libraries(test_pdf_fulltext PRIVATE paper_bib Qt6::Test Qt6::Network)
    add_test(NAME pdf_fulltext COMMAND test_pdf_fulltext)

    qt_add_executable(test_citation_format_v2 tests/unit/test_citation_format_v2.cpp)
    target_include_directories(test_citation_format_v2 PRIVATE src src/ui src/bibliography)
    target_link_libraries(test_citation_format_v2 PRIVATE paper_ui paper_bib
        Qt6::Test Qt6::Widgets)
    add_test(NAME citation_format_v2 COMMAND test_citation_format_v2)

    qt_add_executable(test_editor_ide_core tests/unit/test_editor_ide_core.cpp)
    target_include_directories(test_editor_ide_core PRIVATE src src/core src/editor src/ui src/compile)
    target_link_libraries(test_editor_ide_core PRIVATE paper_editor paper_ui
        Qt6::Test Qt6::Widgets)
    add_test(NAME editor_ide_core COMMAND test_editor_ide_core)

    qt_add_executable(test_editor_interaction_gui tests/unit/test_editor_interaction_gui.cpp)
    target_include_directories(test_editor_interaction_gui PRIVATE src src/core src/editor src/ui src/compile)
    target_link_libraries(test_editor_interaction_gui PRIVATE paper_editor paper_ui
        Qt6::Test Qt6::Widgets)
    add_test(NAME editor_interaction_gui COMMAND test_editor_interaction_gui)

    qt_add_executable(test_command_wizard_gui tests/unit/test_command_wizard_gui.cpp)
    set_target_properties(test_command_wizard_gui PROPERTIES WIN32_EXECUTABLE FALSE)
    target_include_directories(test_command_wizard_gui PRIVATE src src/core src/ui)
    target_compile_definitions(test_command_wizard_gui PRIVATE
        TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests/data")
    target_link_libraries(test_command_wizard_gui PRIVATE paper_core paper_ui
        Qt6::Test Qt6::Widgets)
    add_test(NAME command_wizard_gui COMMAND test_command_wizard_gui)

    qt_add_executable(test_theme_modes tests/unit/test_theme_modes.cpp resources/resources.qrc)
    set_target_properties(test_theme_modes PROPERTIES WIN32_EXECUTABLE FALSE)
    target_include_directories(test_theme_modes PRIVATE src src/ui)
    target_link_libraries(test_theme_modes PRIVATE paper_theme paper_ui
        Qt6::Test Qt6::Widgets)
    add_test(NAME theme_modes COMMAND test_theme_modes)
    set_tests_properties(theme_modes PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

    qt_add_executable(test_editor_macros tests/unit/test_editor_macros.cpp)
    target_include_directories(test_editor_macros PRIVATE src/editor)
    target_link_libraries(test_editor_macros PRIVATE paper_editor Qt6::Test Qt6::Core)
    add_test(NAME editor_macros COMMAND test_editor_macros)

    qt_add_executable(test_settings_engine tests/unit/test_settings_engine.cpp)
    target_include_directories(test_settings_engine PRIVATE src src/ui src/compile src/app)
    target_link_libraries(test_settings_engine PRIVATE paper_ui paper_compile paper_persist
        Qt6::Test Qt6::Widgets)
    add_test(NAME settings_engine COMMAND test_settings_engine)

    # ---- 6.1.4 首启引导页与引擎自检 ----
    qt_add_executable(test_engine_check tests/unit/test_engine_check.cpp)
    target_include_directories(test_engine_check PRIVATE src/compile)
    target_link_libraries(test_engine_check PRIVATE paper_compile Qt6::Test)
    add_test(NAME engine_check COMMAND test_engine_check)

    qt_add_executable(test_welcome_gui tests/unit/test_welcome_gui.cpp resources/resources.qrc)
    target_include_directories(test_welcome_gui PRIVATE src src/ui)
    target_link_libraries(test_welcome_gui PRIVATE paper_ui Qt6::Test Qt6::Widgets)
    add_test(NAME welcome_gui COMMAND test_welcome_gui)
    set_tests_properties(welcome_gui PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

    qt_add_executable(test_delete_lifecycle tests/unit/test_delete_lifecycle.cpp)
    target_include_directories(test_delete_lifecycle PRIVATE src src/core src/editor)
    target_link_libraries(test_delete_lifecycle PRIVATE paper_core paper_editor
        Qt6::Test Qt6::Widgets)
    add_test(NAME delete_lifecycle COMMAND test_delete_lifecycle)

    qt_add_executable(test_visual_actions tests/unit/test_visual_actions.cpp)
    target_include_directories(test_visual_actions PRIVATE src src/core src/editor)
    target_link_libraries(test_visual_actions PRIVATE paper_core paper_editor
        Qt6::Test Qt6::Widgets)
    add_test(NAME visual_actions COMMAND test_visual_actions)

    # ---- v5.6 新增测试 ----
    qt_add_executable(test_task_store tests/unit/test_task_store.cpp)
    target_include_directories(test_task_store PRIVATE src/task src/core)
    target_link_libraries(test_task_store PRIVATE paper_task Qt6::Test Qt6::Sql)
    add_test(NAME task_store COMMAND test_task_store)

    qt_add_executable(test_reference_import tests/unit/test_reference_import.cpp)
    target_include_directories(test_reference_import PRIVATE src/bibliography src/bibliography/csl)
    target_link_libraries(test_reference_import PRIVATE paper_bib Qt6::Test)
    add_test(NAME reference_import COMMAND test_reference_import)

    qt_add_executable(test_csl tests/unit/test_csl.cpp)
    target_include_directories(test_csl PRIVATE src/bibliography src/bibliography/csl)
    target_link_libraries(test_csl PRIVATE paper_bib Qt6::Test)
    add_test(NAME csl COMMAND test_csl)

    qt_add_executable(test_bib_compile tests/unit/test_bib_compile.cpp)
    target_include_directories(test_bib_compile PRIVATE src/compile)
    target_link_libraries(test_bib_compile PRIVATE paper_compile Qt6::Test)
    add_test(NAME bib_compile COMMAND test_bib_compile)

    qt_add_executable(test_table_roundtrip tests/unit/test_table_roundtrip.cpp)
    target_include_directories(test_table_roundtrip PRIVATE src/core src/ui)
    target_link_libraries(test_table_roundtrip PRIVATE paper_core paper_ui Qt6::Test Qt6::Widgets)
    add_test(NAME table_roundtrip COMMAND test_table_roundtrip)

    qt_add_executable(test_math_roundtrip tests/unit/test_math_roundtrip.cpp)
    target_include_directories(test_math_roundtrip PRIVATE src/core src/ui)
    target_link_libraries(test_math_roundtrip PRIVATE paper_core paper_ui Qt6::Test Qt6::Widgets)
    add_test(NAME math_roundtrip COMMAND test_math_roundtrip)

    qt_add_executable(test_paged_layout tests/unit/test_paged_layout.cpp)
    target_include_directories(test_paged_layout PRIVATE src/core src/ui)
    target_link_libraries(test_paged_layout PRIVATE paper_core Qt6::Test Qt6::Gui)
    add_test(NAME paged_layout COMMAND test_paged_layout)

    qt_add_executable(test_revisions_v6 tests/unit/test_revisions_v6.cpp)
    target_include_directories(test_revisions_v6 PRIVATE src/core)
    target_link_libraries(test_revisions_v6 PRIVATE paper_core Qt6::Test)
    add_test(NAME revisions_v6 COMMAND test_revisions_v6)

    qt_add_executable(test_revision_codec tests/unit/test_revision_codec.cpp)
    target_include_directories(test_revision_codec PRIVATE src/core)
    target_link_libraries(test_revision_codec PRIVATE paper_core Qt6::Test)
    add_test(NAME revision_codec COMMAND test_revision_codec)

    qt_add_executable(test_format_painter tests/unit/test_format_painter.cpp)
    target_include_directories(test_format_painter PRIVATE src/editor)
    target_link_libraries(test_format_painter PRIVATE paper_editor Qt6::Test Qt6::Gui)
    add_test(NAME format_painter COMMAND test_format_painter)

    qt_add_executable(test_editor_commands tests/unit/test_editor_commands.cpp)
    target_include_directories(test_editor_commands PRIVATE src/core src/editor)
    target_link_libraries(test_editor_commands PRIVATE paper_core paper_editor Qt6::Test)
    add_test(NAME editor_commands COMMAND test_editor_commands)

    qt_add_executable(test_compile_cache tests/unit/test_compile_cache.cpp)
    target_include_directories(test_compile_cache PRIVATE src/compile)
    target_link_libraries(test_compile_cache PRIVATE paper_compile Qt6::Test)
    add_test(NAME compile_cache COMMAND test_compile_cache)

    qt_add_executable(test_conversion_upgrade tests/unit/test_conversion_upgrade.cpp resources/resources.qrc)
    target_include_directories(test_conversion_upgrade PRIVATE src/convert src/core src/ui)
    target_link_libraries(test_conversion_upgrade PRIVATE paper_convert Qt6::Test)
    add_test(NAME conversion_upgrade COMMAND test_conversion_upgrade)

    qt_add_executable(test_template_gallery tests/unit/test_template_gallery.cpp resources/resources.qrc)
    target_include_directories(test_template_gallery PRIVATE src/convert src/core src/ui)
    target_link_libraries(test_template_gallery PRIVATE paper_convert paper_ui Qt6::Test Qt6::Widgets)
    add_test(NAME template_gallery COMMAND test_template_gallery)
    set_tests_properties(template_gallery PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

    qt_add_executable(paper_write_e2e
        tools/paper_write_e2e/main.cpp
        tools/paper_write_e2e/steps.json
        resources/resources.qrc)
    set_target_properties(paper_write_e2e PROPERTIES WIN32_EXECUTABLE FALSE)
    target_include_directories(paper_write_e2e PRIVATE
        src src/core src/editor src/ui src/bibliography src/convert)
    target_link_libraries(paper_write_e2e PRIVATE
        paper_core paper_editor paper_ui paper_bib paper_convert
        Qt6::Test Qt6::Widgets)
    add_test(NAME paper_write_e2e COMMAND paper_write_e2e
        ${CMAKE_CURRENT_BINARY_DIR}/../qa-real/e2e/run)
    set_tests_properties(paper_write_e2e PROPERTIES LABELS e2e)
endif()

# ---------------- 安装 ----------------
if(APPLE)
    install(TARGETS PaperStudio RUNTIME DESTINATION bin BUNDLE DESTINATION .)
else()
    install(TARGETS PaperStudio RUNTIME DESTINATION bin)
endif()
