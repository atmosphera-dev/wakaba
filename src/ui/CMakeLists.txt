# SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
# SPDX-License-Identifier: GPL-3.0-or-later

find_package(Qt6 6.8 REQUIRED COMPONENTS Gui Qml Quick)
qt_policy(SET QTP0001 NEW)
qt_policy(SET QTP0004 NEW)

set_source_files_properties(Theme.qml PROPERTIES QT_QML_SINGLETON_TYPE TRUE)

qt_add_library(wakaba_ui STATIC)
set(logo_dir "${PROJECT_SOURCE_DIR}/assets/logo")
qt_add_resources(wakaba_ui logo
    PREFIX "/logo" BASE "${logo_dir}"
    FILES "${logo_dir}/wakaba_mark.svg"
          "${logo_dir}/wakaba_lockup.svg"
)
set(place_dir "${PROJECT_SOURCE_DIR}/assets/places")
qt_add_resources(wakaba_ui place_icons
    PREFIX "/places" BASE "${place_dir}"
    FILES "${place_dir}/no-profile.svg" "${place_dir}/guest.svg"
)
set(icon_dir "${PROJECT_SOURCE_DIR}/assets/profile-icons")
file(GLOB icons CONFIGURE_DEPENDS
    "${icon_dir}/png/64/*.png" "${icon_dir}/png/128/*.png" "${icon_dir}/png/256/*.png")
qt_add_resources(wakaba_ui profile_icons
    PREFIX "/profile-icons" BASE "${icon_dir}"
    FILES "${icon_dir}/manifest.json" ${icons}
)
qt_add_qml_module(wakaba_ui
    URI Wakaba.Ui
    OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/qml/Wakaba/Ui"
    IMPORT_PATH "${CMAKE_BINARY_DIR}/qml"
    DEPENDENCIES QtQuick InterActive
    SOURCES
        altkey.cpp altkey.h
        codewrap.cpp codewrap.h
        heldkeys.cpp heldkeys.h
        matchedrows.cpp matchedrows.h
        tagrows.cpp tagrows.h
        otherplacekey.cpp otherplacekey.h
        passwordhandover.h
        passwordinput.cpp passwordinput.h
        pointeraim.cpp pointeraim.h
        profileicons.cpp profileicons.h
        roundedpicture.cpp roundedpicture.h
        rowheights.cpp rowheights.h
        rowmeasure.h
        rowview.cpp rowview.h
        secrettext.cpp secrettext.h
        sourcemeasure.cpp sourcemeasure.h
        sourceplaces.cpp sourceplaces.h
        wheelsteps.cpp wheelsteps.h
    QML_FILES
        AboutCard.qml
        AddressField.qml
        AddressRow.qml
        AppMenu.qml
        Book.qml
        Brand.qml
        BrandMark.qml
        BusyCard.qml
        CardPlate.qml
        ChangePasswordPage.qml
        ChoiceList.qml
        CodeText.qml
        ColorMixer.qml
        ColorPicker.qml
        Colors.js
        ColorSlider.qml
        CreateProfilePage.qml
        DeleteProfileButton.qml
        DownloadStrip.qml
        Durations.js
        EmptyPane.qml
        ExpandedBox.qml
        FieldLabel.qml
        FindBar.qml
        FullScreenNotice.qml
        Fields.js
        FirstStartPage.qml
        FlatButton.qml
        FocusKeeper.qml
        FocusRing.qml
        FoldedSource.qml
        FolderChoice.qml
        ForgetQuestion.qml
        HandleProblemText.qml
        Geometry.js
        HiddenNote.qml
        Icon.qml
        IconPicker.qml
        PickerTargets.qml
        InfoBar.qml
        JoiningLine.qml
        LeafButton.qml
        LeafColumn.qml
        LeafHeading.qml
        LeafNote.qml
        LeafPane.qml
        LeafRule.qml
        LeafText.qml
        LockPage.qml
        MenuButton.qml
        MenuEntry.qml
        MenuLine.qml
        Numbers.js
        NumberScrubber.qml
        PageMenu.qml
        PagePane.qml
        PageSizeReset.qml
        PaneLabel.qml
        PasswordChoice.qml
        PasswordField.qml
        PlaceButtons.qml
        PlaceEntry.qml
        PlacesMenu.qml
        PlaceRow.qml
        PlainMenu.qml
        PopupNotice.qml
        PressWatch.qml
        Dots.qml
        ProblemText.qml
        ProfileAction.qml
        ProfileEntry.qml
        ProfileIdentity.qml
        ProfileLink.qml
        ProfileNavigationPress.qml
        ProfileButton.qml
        ProfileLock.qml
        ProfileColumn.qml
        ProfileEntries.qml
        QuestionCard.qml
        Records.js
        RecordSource.qml
        ScrollArea.qml
        Scrolling.qml
        SettingLink.qml
        SettingsPage.qml
        SettingSwitch.qml
        SetupView.qml
        SiteDetails.qml
        SiteList.qml
        SiteListEditor.qml
        SiteRecord.qml
        SiteRecordsPage.qml
        SiteRow.qml
        SiteSettings.qml
        SideSwitch.qml
        SourceEditor.qml
        SourceMarkup.js
        SourcePane.qml
        SourceRow.qml
        SourceTags.qml
        SourceView.qml
        Spine.qml
        Spread.qml
        StyleRow.qml
        NewStyleLine.qml
        LinkButton.qml
        StyleField.qml
        StyleProblems.js
        StylesView.qml
        TypeableText.qml
        TabItem.qml
        TabStrip.qml
        TopRow.qml
        TextBox.qml
        Theme.qml
        ThinScrollBar.qml
        Tip.qml
        UiText.qml
        WindowView.qml
        Words.js
    RESOURCES
        fonts/WakabaMono.ttf
        fonts/WakabaSans.ttf
        fonts/WakabaSerif.ttf
)
target_include_directories(wakaba_ui PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(wakaba_ui PUBLIC
    wakaba_core interactive_scrolling interactive_scrollingplugin Qt6::Quick
)
