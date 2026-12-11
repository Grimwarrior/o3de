/*
 * Copyright (c) Contributors to the Open 3D Engine Project.
 * For complete copyright and license terms please see the LICENSE at the root of this distribution.
 *
 * SPDX-License-Identifier: Apache-2.0 OR MIT
 *
 */

#include <AzCore/IO/ByteContainerStream.h>
#include <AzCore/Serialization/Json/JsonSerialization.h>
#include <AzCore/Serialization/Json/JsonUtils.h>
#include <AzCore/Serialization/Json/JsonSerializationSettings.h>
#include <AzCore/Serialization/Json/JsonSystemComponent.h>
#include <AzCore/Serialization/Json/RegistrationContext.h>
#include <AzCore/Serialization/SerializeContext.h>
#include <AzCore/UnitTest/TestTypes.h>
#include <AzCore/Component/ComponentApplication.h>
#include <AzTest/AzTest.h>

#include <OpenParticleSystem/ParticleOverrides.h>

namespace UnitTest
{
    // Loads and stores the way a level prefab does: JsonDeserializerSettings::m_clearContainers stays false, so a container that
    // already holds elements is appended to rather than replaced.
    class ParticleOverridesJsonTests : public LeakDetectionFixture
    {
    public:
        void SetUp() override
        {
            LeakDetectionFixture::SetUp();
            m_serializeContext = AZStd::make_unique<AZ::SerializeContext>();
            m_registrationContext = AZStd::make_unique<AZ::JsonRegistrationContext>();
            m_jsonSystemDescriptor.reset(AZ::JsonSystemComponent::CreateDescriptor());
            m_jsonSystemDescriptor->Reflect(m_serializeContext.get());
            m_jsonSystemDescriptor->Reflect(m_registrationContext.get());
            OpenParticle::ParticleOverrideSettings::Reflect(m_serializeContext.get());
        }

        void TearDown() override
        {
            m_registrationContext->EnableRemoveReflection();
            m_serializeContext->EnableRemoveReflection();
            m_jsonSystemDescriptor->Reflect(m_serializeContext.get());
            m_jsonSystemDescriptor->Reflect(m_registrationContext.get());
            OpenParticle::ParticleOverrideSettings::Reflect(m_serializeContext.get());
            m_serializeContext->DisableRemoveReflection();
            m_registrationContext->DisableRemoveReflection();
            m_jsonSystemDescriptor.reset();
            m_registrationContext.reset();
            m_serializeContext.reset();
            LeakDetectionFixture::TearDown();
        }

        AZStd::string Save(const OpenParticle::ParticleOverrideSettings& settings)
        {
            AZStd::string out;
            AZ::IO::ByteContainerStream<AZStd::string> stream(&out);
            AZ::JsonSerializerSettings saveSettings;
            saveSettings.m_serializeContext = m_serializeContext.get();
            saveSettings.m_registrationContext = m_registrationContext.get();
            const OpenParticle::ParticleOverrideSettings defaults;
            EXPECT_TRUE(AZ::JsonSerializationUtils::SaveObjectToStream(&settings, stream, &defaults, &saveSettings).IsSuccess());
            return out;
        }

        void Load(OpenParticle::ParticleOverrideSettings& settings, AZStd::string_view json)
        {
            AZ::JsonDeserializerSettings loadSettings;
            loadSettings.m_serializeContext = m_serializeContext.get();
            loadSettings.m_registrationContext = m_registrationContext.get();
            loadSettings.m_clearContainers = false;
            const auto outcome = AZ::JsonSerializationUtils::LoadObjectFromString(settings, json, &loadSettings);
            ASSERT_TRUE(outcome.IsSuccess()) << outcome.GetError().c_str();
        }

        AZStd::unique_ptr<AZ::SerializeContext> m_serializeContext;
        AZStd::unique_ptr<AZ::JsonRegistrationContext> m_registrationContext;
        AZStd::unique_ptr<AZ::ComponentDescriptor> m_jsonSystemDescriptor;
    };

    // Each load used to add the two default keys on top of the saved ones.
    TEST_F(ParticleOverridesJsonTests, ColorKeys_SaveLoadSaveLoad_KeepTheirLength)
    {
        OpenParticle::ParticleOverrideSettings settings;
        settings.m_allEmitters.m_colorOverLife = OpenParticle::EmitterOverrideSettings::DefaultColorOverLife();
        settings.m_allEmitters.m_secondColorOverLife = OpenParticle::EmitterOverrideSettings::DefaultColorOverLife();
        settings.m_emitters.resize(1);
        settings.m_emitters[0].m_colorOverLife = OpenParticle::EmitterOverrideSettings::DefaultColorOverLife();

        AZStd::string saved = Save(settings);
        for (int round = 0; round < 3; ++round)
        {
            OpenParticle::ParticleOverrideSettings loaded;
            Load(loaded, saved);
            EXPECT_EQ(loaded.m_allEmitters.m_colorOverLife.size(), 2u);
            EXPECT_EQ(loaded.m_allEmitters.m_secondColorOverLife.size(), 2u);
            ASSERT_EQ(loaded.m_emitters.size(), 1u);
            EXPECT_EQ(loaded.m_emitters[0].m_colorOverLife.size(), 2u);
            EXPECT_EQ(Save(loaded), saved);
            saved = Save(loaded);
        }
    }

    // An authored gradient comes back unchanged.
    TEST_F(ParticleOverridesJsonTests, ColorKeys_AuthoredGradient_LoadsExactly)
    {
        OpenParticle::ParticleOverrideSettings settings;
        settings.m_allEmitters.m_overrideColorOverLife = true;
        settings.m_allEmitters.m_colorOverLife = { { 0.0f, AZ::Color(1, 0, 0, 1) }, { 0.5f, AZ::Color(0, 1, 0, 1) }, { 1.0f, AZ::Color(0, 0, 1, 0) } };

        OpenParticle::ParticleOverrideSettings loaded;
        Load(loaded, Save(settings));
        ASSERT_EQ(loaded.m_allEmitters.m_colorOverLife.size(), 3u);
        EXPECT_FLOAT_EQ(loaded.m_allEmitters.m_colorOverLife[1].m_time, 0.5f);
        EXPECT_TRUE(loaded.m_allEmitters.m_colorOverLife[1].m_color.IsClose(AZ::Color(0, 1, 0, 1)));
    }

    // Levels saved before the fix hold the default pair repeated; they still load as saved.
    TEST_F(ParticleOverridesJsonTests, ColorKeys_AlreadyBloatedList_LoadsAsSaved)
    {
        const char* bloated = R"({
            "Type": "JsonSerialization", "Version": 1, "ClassName": "OpenParticle::ParticleOverrideSettings",
            "ClassData": {"AllEmitters": {"ColorOverLife": [
                {}, {"Time": 1.0, "Color": [1.0, 1.0, 1.0, 0.0]},
                {}, {"Time": 1.0, "Color": [1.0, 1.0, 1.0, 0.0]},
                {}, {"Time": 1.0, "Color": [1.0, 1.0, 1.0, 0.0]}]}}})";
        OpenParticle::ParticleOverrideSettings loaded;
        Load(loaded, bloated);
        EXPECT_EQ(loaded.m_allEmitters.m_colorOverLife.size(), 6u);
        EXPECT_FLOAT_EQ(loaded.m_allEmitters.m_colorOverLife[5].m_time, 1.0f);
    }
}

AZ_UNIT_TEST_HOOK(DEFAULT_UNIT_TEST_ENV);
