#
# Copyright (c) Contributors to the Open 3D Engine Project.
# For complete copyright and license terms please see the LICENSE at the root of this distribution.
#
# SPDX-License-Identifier: Apache-2.0 OR MIT
#
#

set(FILES
    Tests/ParticleOverridesTests.cpp
    # Compiled directly: the Static library pulls in Atom, whose static initialisers need a running name dictionary.
    Source/Runtime/OpenParticleSystem/ParticleOverrides.h
    Source/Runtime/OpenParticleSystem/ParticleOverrides.cpp
)
