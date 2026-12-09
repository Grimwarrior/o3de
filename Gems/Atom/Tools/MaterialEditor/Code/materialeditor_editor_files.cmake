#
# Copyright (c) Contributors to the Open 3D Engine Project.
# For complete copyright and license terms please see the LICENSE at the root of this distribution.
#
# SPDX-License-Identifier: Apache-2.0 OR MIT
#
#

# Sources for the Editor-hosted pane: everything but the standalone application shell.

set(FILES
    Source/Editor/MaterialEditorEditorSystemComponent.cpp
    Source/Editor/MaterialEditorEditorSystemComponent.h
    Source/Editor/MaterialEditorPaneWindow.cpp
    Source/Editor/MaterialEditorPaneWindow.h

    Source/Document/MaterialDocument.cpp
    Source/Document/MaterialDocument.h
    Source/Document/MaterialDocumentRequestBus.h

    Source/Window/MaterialEditor.qrc
    Source/Window/MaterialEditorMainWindow.cpp
    Source/Window/MaterialEditorMainWindow.h
    Source/Window/MaterialEditorViewportContent.cpp
    Source/Window/MaterialEditorViewportContent.h
)
