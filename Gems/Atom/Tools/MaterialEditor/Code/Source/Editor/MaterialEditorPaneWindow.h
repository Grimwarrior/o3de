/*
 * Copyright (c) Contributors to the Open 3D Engine Project.
 * For complete copyright and license terms please see the LICENSE at the root of this distribution.
 *
 * SPDX-License-Identifier: Apache-2.0 OR MIT
 *
 */

#pragma once

#include <AzToolsFramework/AssetBrowser/AssetBrowserBus.h>
#include <Window/MaterialEditorMainWindow.h>

namespace MaterialEditor
{
    //! The standalone tool's main window, docked in an Editor view pane. It adds what the application shell and a top level window
    //! provide there: asset browser actions and keyboard shortcuts that stay inside the Material Editor.
    class MaterialEditorPaneWindow
        : public MaterialEditorMainWindow
        , private AzToolsFramework::AssetBrowser::AssetBrowserInteractionNotificationBus::Handler
    {
    public:
        AZ_CLASS_ALLOCATOR(MaterialEditorPaneWindow, AZ::SystemAllocator);

        //! Constructed by RegisterViewPane with a null parent and reparented afterwards.
        explicit MaterialEditorPaneWindow(QWidget* parent = nullptr);
        ~MaterialEditorPaneWindow() override;

        // AtomToolsFramework::AtomToolsMainMenuRequestBus::Handler overrides...
        void CreateMenus(QMenuBar* menuBar) override;

    protected:
        // QWidget overrides...
        bool event(QEvent* event) override;
        void closeEvent(QCloseEvent* closeEvent) override;

    private:
        // AzToolsFramework::AssetBrowser::AssetBrowserInteractionNotificationBus::Handler overrides...
        void AddContextMenuActions(
            QWidget* caller,
            QMenu* menu,
            const AZStd::vector<const AzToolsFramework::AssetBrowser::AssetBrowserEntry*>& entries) override;

        //! Moves the shortcuts of the menu actions from the surrounding Editor window to this widget.
        void ScopeShortcutsToPane(const QList<QAction*>& menuActions);
    };
} // namespace MaterialEditor
