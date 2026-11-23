#pragma once
#include <Assets/AssetPipeline.hpp>
#include <Math/Vector.hpp>
#include <UtilityClasses/StlExtensions.hpp>
#include <type_traits>

#include "ImGui/ocornut/imgui.h"

namespace SF::Engine
{
    enum DnDResult
    {
        Continue,
        NewUUID,
    };

    template<typename T>
        requires std::is_base_of_v<AssetBase, T> && Reflection::HasRtti<T> && has_dnd_tag_v<T>
    DnDResult DnDField(const Vec2 size, UUID curr)
    {
        ImDrawList *dl = ImGui::GetWindowDrawList();
        Vec2 pos       = ImGui::GetItemRectMin();
        dl->AddRect(size, size, PackCol32(29, 29, 29, 1));
        dl->AddText(pos, PackCol32(1, 1, 1, 1), curr.ToString().c_str());

        const auto *ac = AssetController::Get();

        AssetBase *asset = ac->FindByUUID(curr).get();

        if (ImGui::BeginDragDropTarget())
        {
            if (const ImGuiPayload *payload = ImGui::AcceptDragDropPayload(T::RTTI_TypeName()))
            {
                UUID newData = UUID::FromBytes(static_cast<uint8_t *>(payload->Data));
                asset        = ac->FindByUUID(newData).get();
            }

            ImGui::EndDragDropTarget();
        }
        // DrawAssetCard(&asset);

        return Continue;
    }
} // namespace SF::Engine
