peakemi_add_module(ui
    QT_AUTOMOC
    QT_AUTORCC
    SOURCES
        "${PROJECT_SOURCE_DIR}/resources/peakemi.qrc"
        dialogs/AboutDialog.cpp
        dialogs/CurveEditorDialog.cpp
        dialogs/PluginManagerDialog.cpp
        dialogs/ReportTemplateDialog.cpp
        dialogs/CalculatorDialog.cpp
        dialogs/CommandPalette.cpp
        dialogs/FixJournalDialog.cpp
        dialogs/NearFieldDialog.cpp
        dialogs/RunHistoryDialog.cpp
        dialogs/SessionSetupDialog.cpp
        dialogs/TransmissionDialog.cpp
        dialogs/UpdateDialog.cpp
        dialogs/SetupLibraryDialog.cpp
        docks/CampaignDock.cpp
        docks/InstrumentDock.cpp
        docks/LogDock.cpp
        docks/MarkersDock.cpp
        docks/ResultsDock.cpp
        docks/RunConfigDock.cpp
        docks/TracesDock.cpp
        models/ResultsTableModel.cpp
        models/RunController.cpp
        models/LiveViewServer.cpp
        models/ScriptServer.cpp
        models/UpdateChecker.cpp
        plot/CampaignPlot.cpp
        plot/PainterPlotBackend.cpp
        plot/SessionPlot.cpp
        plot/WaterfallView.cpp
        theme/Theme.cpp
        widgets/AnalyzerPanel.cpp
        widgets/SetupDiagramView.cpp
        windows/MainWindow.cpp
    HEADERS
        include/peakemi/ui/AboutDialog.h
        include/peakemi/ui/AnalyzerPanel.h
        include/peakemi/ui/CampaignDock.h
        include/peakemi/ui/CommandPalette.h
        include/peakemi/ui/CampaignPlot.h
        include/peakemi/ui/CurveEditorDialog.h
        include/peakemi/ui/IPlotBackend.h
        include/peakemi/ui/InstrumentDock.h
        include/peakemi/ui/LogDock.h
        include/peakemi/ui/MarkersDock.h
        include/peakemi/ui/MainWindow.h
        include/peakemi/ui/PainterPlotBackend.h
        include/peakemi/ui/PluginManagerDialog.h
        include/peakemi/ui/ReportTemplateDialog.h
        include/peakemi/ui/ResultsDock.h
        include/peakemi/ui/ResultsTableModel.h
        include/peakemi/ui/RunConfigDock.h
        include/peakemi/ui/RunController.h
        include/peakemi/ui/LiveViewServer.h
        include/peakemi/ui/ScriptServer.h
        include/peakemi/ui/SessionPlot.h
        include/peakemi/ui/WaterfallView.h
        include/peakemi/ui/CalculatorDialog.h
        include/peakemi/ui/FixJournalDialog.h
        include/peakemi/ui/NearFieldDialog.h
        include/peakemi/ui/RunHistoryDialog.h
        include/peakemi/ui/SessionSetupDialog.h
        include/peakemi/ui/TransmissionDialog.h
        include/peakemi/ui/UpdateChecker.h
        include/peakemi/ui/UpdateDialog.h
        include/peakemi/ui/SetupDiagramView.h
        include/peakemi/ui/SetupLibraryDialog.h
        include/peakemi/ui/Theme.h
        include/peakemi/ui/TracesDock.h
    PUBLIC
        peakemi::core
        peakemi::hal
        peakemi::drivers
        peakemi::python
        peakemi::reporting
        Qt6::Network
        Qt6::Widgets
        Qt6::Svg)

# The probe tone (Run > Probe tone) needs Qt Multimedia. It is optional: a Qt
# without the module builds PeakEmi without the tone, and the menu says why.
find_package(Qt6 ${PEAKEMI_QT_MIN_VERSION} QUIET COMPONENTS Multimedia)
if(Qt6Multimedia_FOUND)
    target_sources(peakemi_ui PRIVATE
        models/ProbeTone.cpp
        include/peakemi/ui/ProbeTone.h)
    target_link_libraries(peakemi_ui PUBLIC Qt6::Multimedia)
    target_compile_definitions(peakemi_ui PUBLIC PEAKEMI_HAVE_AUDIO=1)
    message(STATUS "Probe tone: on (Qt Multimedia ${Qt6Multimedia_VERSION})")
else()
    message(STATUS "Probe tone: off (Qt Multimedia not found)")
endif()
