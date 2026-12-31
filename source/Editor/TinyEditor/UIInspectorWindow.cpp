/*******************************************************************************
 * MIT License
 *
 * Copyright (c) 2024 Answer Wong
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to deal
 * in the Software without restriction, including without limitation the rights
 * to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 * copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in all
 * copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
 * SOFTWARE.
 ******************************************************************************/


#include "UIInspectorWindow.h"
#include "EditorEventDefine.h"
#include "GUIExtension/ImGuiExtension.h"
#include "Documents/EditorDocumentManager.h"
#include "SelectionManager.h"
#include "Edit/EditorEditService.h"
#include <algorithm>
#include <cstring>
#include <utility>


namespace Tiny3D
{
    NS_BEGIN(Editor)

    namespace
    {
        /// game object 名称编辑缓冲区大小
        constexpr size_t kNameBufferSize = 256;

        /// Add Component 候选菜单的 ImGui 标识
        const char * const kAddComponentPopup = "AddComponentPopup";
        /// 组件标题右键菜单的 ImGui 标识
        const char * const kComponentContextMenu = "ComponentContextMenu";

        /// Add Component 候选列表可见的行数，超出后在弹窗内滚动
        constexpr int32_t kCandidateVisibleRows = 10;

        /**
         * 判断组件是否为场景树节点组件（Transform 系）
         */
        bool isTransformComponent(const Component *component)
        {
            const RTTRType type = RTTRType::get(*component);
            const RTTRType transformType = RTTRType::get<TransformNode>();

            return (type == transformType || type.is_derived_from(transformType));
        }

        /**
         * 组件在 inspector 上的分组次序，参考 Unity：先场景变换，再摄像机、
         * 灯光、渲染相关，最后是包围体与用户脚本
         */
        enum ComponentOrder : int32_t
        {
            kOrderTransform = 0,
            kOrderCamera,
            kOrderLight,
            kOrderRenderable,
            kOrderBound,
            /// 未归类的引擎组件
            kOrderOther,
            /// 用户脚本，与 Unity 一致排在最后
            kOrderBehaviour
        };

        /**
         * 取组件所属的分组。按基类判定，新增派生类无需改动这里
         */
        int32_t getComponentOrder(const Component *component)
        {
            static const std::pair<RTTRType, int32_t> orders[] =
            {
                { RTTRType::get<TransformNode>(), kOrderTransform  },
                { RTTRType::get<Camera>(),        kOrderCamera     },
                { RTTRType::get<Light>(),         kOrderLight      },
                { RTTRType::get<Renderable>(),    kOrderRenderable },
                { RTTRType::get<Bound>(),         kOrderBound      },
                { RTTRType::get<Behaviour>(),     kOrderBehaviour  }
            };

            const RTTRType type = RTTRType::get(*component);

            for (const auto &entry : orders)
            {
                if (type == entry.first || type.is_derived_from(entry.first))
                {
                    return entry.second;
                }
            }

            return kOrderOther;
        }

        /**
         * 取类名的最后一段作为界面显示名。
         * RTTR 注册的是带命名空间的全名（如 "Tiny3D::Camera"），直接显示过于冗长
         */
        String toDisplayName(const String &fullName)
        {
            const size_t pos = fullName.rfind("::");

            return (pos == String::npos) ? fullName : fullName.substr(pos + 2);
        }
    }

    //--------------------------------------------------------------------------

    TResult UIInspectorWindow::onCreate()
    {
        ON_MEMBER(kEvtGameObjectSelected, UIInspectorWindow::onGameObjectSelected);

        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    void UIInspectorWindow::onDestroy()
    {
        if (EditorEditService::getInstancePtr() != nullptr)
        {
            EDIT_SERVICE.finishAllContinuousEdits(true);
        }
        mSelectedGameObject = nullptr;
        mSelectedGameObjectUUID = UUID::INVALID;

        unregisterAllEvent();

        UIDockingWindow::onDestroy();
    }

    //--------------------------------------------------------------------------

    bool UIInspectorWindow::onGameObjectSelected(EventParam *param, TINSTANCE sender)
    {
        // 选中目标切换前收敛之前的连续编辑会话，防止失焦/控件消失挂死
        if (EditorEditService::getInstancePtr() != nullptr)
        {
            EDIT_SERVICE.finishAllContinuousEdits(true);
        }

        if (param == nullptr)
        {
            mSelectedGameObject = nullptr;
            mSelectedGameObjectUUID = UUID::INVALID;
            return true;
        }

        EventParamGameObjectSelected *para
            = static_cast<EventParamGameObjectSelected *>(param);
        mSelectedGameObject = para->arg1;
        mSelectedGameObjectUUID = (mSelectedGameObject != nullptr)
            ? mSelectedGameObject->getUUID() : UUID::INVALID;

        return true;
    }

    //--------------------------------------------------------------------------

    void UIInspectorWindow::onGUI()
    {
        // 优先从 SelectionManager 实时解析当前活动文档中的主选对象（避免 Undo/Redo 后残留旧对象）
        if (EditorDocumentManager::getInstancePtr() != nullptr
            && SelectionManager::getInstancePtr() != nullptr)
        {
            const DocumentKey activeDoc = DOCUMENT_MGR.getActiveDocument();
            if (activeDoc.isValid())
            {
                GameObject *resolved = SELECTION_MGR.resolvePrimaryGameObject(activeDoc);
                mSelectedGameObject = resolved;
                mSelectedGameObjectUUID = (resolved != nullptr) ? resolved->getUUID() : UUID::INVALID;
            }
        }

        if (mSelectedGameObject == nullptr)
        {
            ImGui::TextDisabled("No game object selected.");
            return;
        }

        drawHeader();

        ImGui::Separator();

        drawComponents();

        ImGui::Separator();

        drawAddComponentButton();

        applyPendingActions();
    }

    //--------------------------------------------------------------------------

    void UIInspectorWindow::drawHeader()
    {
        GameObject *gameObject = mSelectedGameObject;
        const DocumentKey activeDoc = (EditorDocumentManager::getInstancePtr() != nullptr)
            ? DOCUMENT_MGR.getActiveDocument() : DocumentKey{};

        bool active = gameObject->isActive();
        if (ImGui::Checkbox("##Active", &active))
        {
            if (activeDoc.isValid() && EditorEditService::getInstancePtr() != nullptr)
            {
                EDIT_SERVICE.setGameObjectsActive(activeDoc, { gameObject->getUUID() }, active);
            }
            else
            {
                gameObject->setActive(active);
                notifySceneModified();
            }
        }

        ImGui::SameLine();

        char name[kNameBufferSize] = { 0 };
        const String &current = gameObject->getName();
        const size_t length = std::min(current.length(), kNameBufferSize - 1);
        ::memcpy(name, current.c_str(), length);

        ImGui::SetNextItemWidth(-FLT_MIN);
        if (ImGui::InputText("##Name", name, kNameBufferSize))
        {
            if (activeDoc.isValid() && EditorEditService::getInstancePtr() != nullptr)
            {
                EDIT_SERVICE.renameGameObject(activeDoc, gameObject->getUUID(), String(name));
            }
            else
            {
                RTTRObject instance(*gameObject);
                rttr::property prop
                    = instance.get_derived_type().get_property("Name");

                if (prop.is_valid() && prop.set_value(instance, String(name)))
                {
                    notifySceneModified();
                }
            }
        }

        ImGui::TextDisabled("UUID : %s", gameObject->getUUID().toString().c_str());

        PrefabInstancePtr prefabLink = gameObject->getComponent<PrefabInstance>();
        if (prefabLink != nullptr)
        {
            const ImVec4 &prefabColor = ImTheme::getPalette().prefabText;

            ImGui::Spacing();
            ImGui::TextColored(prefabColor, "Prefab Instance");
            ImGui::TextDisabled("Source : %s",
                prefabLink->getSourcePrefabUUID().toString().c_str());

            const auto &mods = prefabLink->getModifications();

            // 左标签、右下拉，与 ImPropertyDrawer 属性行对齐
            {
                const float labelWidth = ImClamp(
                    ImGui::GetContentRegionAvail().x * 0.40f, 80.0f, 200.0f);

                ImGui::AlignTextToFramePadding();
                ImGui::TextUnformatted("Overrides");
                ImGui::SameLine(labelWidth + ImGui::GetStyle().ItemInnerSpacing.x);
                ImGui::PushItemWidth(-FLT_MIN);

                if (ImGui::BeginCombo("##Overrides",
                    mods.empty() ? "No Overrides" : "Overrides"))
                {
                    for (const auto &mod : mods)
                    {
                        ImGui::TextColored(prefabColor, "%s",
                            mod.getPropertyPath().c_str());
                    }
                    ImGui::EndCombo();
                }

                ImGui::PopItemWidth();
            }

            if (ImGui::Button("Apply All"))
            {
                prefabLink->recordOverridesFromSource();
                prefabLink->applyToPrefabAsset();
                notifySceneModified();
            }
            ImGui::SameLine();
            if (ImGui::Button("Revert All"))
            {
                prefabLink->revertAll();
                notifySceneModified();
            }
            ImGui::SameLine();
            if (ImGui::Button("Unpack"))
            {
                PrefabInstance::unpackPrefab(gameObject,
                    PrefabInstance::UnpackMode::kOutermostRootOnly);
                notifySceneModified();
            }
        }
    }

    //--------------------------------------------------------------------------

    void UIInspectorWindow::drawComponents()
    {
        GameObject *gameObject = mSelectedGameObject;

        TArray<ComponentPtr> components = gameObject->getComponents<Component>();

        // 组件存放在无序容器里，这里先按组件分类排、同类再按类名排，既避免面板上的
        // 组件次序在不同场景加载之间跳变，也让不同 game object 的同类组件位置一致
        std::sort(components.begin(), components.end(),
            [](const ComponentPtr &lhs, const ComponentPtr &rhs)
            {
                const int32_t lhsOrder = getComponentOrder(lhs);
                const int32_t rhsOrder = getComponentOrder(rhs);

                if (lhsOrder != rhsOrder)
                {
                    return lhsOrder < rhsOrder;
                }

                return RTTRType::get(*lhs).get_name().to_string()
                    < RTTRType::get(*rhs).get_name().to_string();
            });

        for (auto &component : components)
        {
            Component *comp = component;
            if (comp == nullptr)
            {
                continue;
            }

            drawComponent(comp);
        }
    }

    //--------------------------------------------------------------------------

    void UIInspectorWindow::drawComponent(Component *component)
    {
        RTTRObject instance(*component);
        const String title
            = toDisplayName(instance.get_derived_type().get_name().to_string());

        // 不同组件可能存在同名属性，用组件地址隔离 ImGui 控件 ID
        ImGui::PushID(component);

        ImGui::Separator();

        drawComponentSwitch(component);

        ImGui::SameLine();

        const ImSemanticPalette &palette = ImTheme::getPalette();
        ImGui::PushStyleColor(ImGuiCol_Header, palette.sectionHeaderBg);
        ImGui::PushStyleColor(ImGuiCol_HeaderHovered, palette.sectionHeaderHovered);
        ImGui::PushStyleColor(ImGuiCol_HeaderActive, palette.sectionHeaderActive);

        const bool expanded = ImGui::CollapsingHeader(title.c_str(),
            ImGuiTreeNodeFlags_DefaultOpen);

        ImGui::PopStyleColor(3);

        // 右键菜单必须紧跟在标题控件之后，才会挂到该标题上
        if (ImGui::BeginPopupContextItem(kComponentContextMenu))
        {
            if (ImGui::MenuItem("Reset"))
            {
                mPendingResetComponentUUID = component->getUUID();
            }

            // transform 承载了场景树的父子关系，移除会让子节点失去挂点，
            // 与 Unity 一致禁止移除
            const bool removable = !isTransformComponent(component);

            if (ImGui::MenuItem("Remove Component", nullptr, false, removable))
            {
                mPendingRemoveComponentUUID = component->getUUID();
            }

            ImGui::EndPopup();
        }

        if (expanded)
        {
            const DocumentKey activeDoc = (EditorDocumentManager::getInstancePtr() != nullptr)
                ? DOCUMENT_MGR.getActiveDocument() : DocumentKey{};

            if (activeDoc.isValid() && EditorEditService::getInstancePtr() != nullptr)
            {
                // 通过 ED-03 统一编辑服务绘制与写入组件属性（含连续会话与资源自动同步）
                ImPropertyDrawer::drawComponent(activeDoc, mSelectedGameObjectUUID, component);
            }
            else if (ImPropertyDrawer::drawObject(instance))
            {
                notifySceneModified();
            }
        }

        ImGui::PopID();
    }

    //--------------------------------------------------------------------------

    void UIInspectorWindow::drawComponentSwitch(Component *component)
    {
        // 没有开关的组件（Transform 等）也占住同样宽度，标题才能对齐成一列
        if (!component->supportsEnabled())
        {
            const float size = ImGui::GetFrameHeight();
            ImGui::Dummy(ImVec2(size, size));
            return;
        }

        bool enabled = component->isEnabled();

        if (ImGui::Checkbox("##Enabled", &enabled))
        {
            const DocumentKey activeDoc = (EditorDocumentManager::getInstancePtr() != nullptr)
                ? DOCUMENT_MGR.getActiveDocument() : DocumentKey{};
            if (activeDoc.isValid() && EditorEditService::getInstancePtr() != nullptr)
            {
                EDIT_SERVICE.setComponentEnabled(activeDoc, mSelectedGameObjectUUID,
                    component->getUUID(), enabled);
            }
            else
            {
                component->setEnabled(enabled);
                notifySceneModified();
            }
        }
    }

    //--------------------------------------------------------------------------

    void UIInspectorWindow::drawAddComponentButton()
    {
        if (ImGui::Button("Add Component", ImVec2(-FLT_MIN, 0.0f)))
        {
            collectComponentCandidates();
            mComponentFilter.Clear();

            ImGui::OpenPopup(kAddComponentPopup);
        }

        if (!ImGui::BeginPopup(kAddComponentPopup))
        {
            return;
        }

        // 菜单弹出的首帧把键盘焦点放到搜索框上，省去一次点击
        if (ImGui::IsWindowAppearing())
        {
            ImGui::SetKeyboardFocusHere();
        }

        mComponentFilter.Draw("##ComponentFilter");

        const GameObject *gameObject = mSelectedGameObject;
        const float listHeight
            = ImGui::GetTextLineHeightWithSpacing() * kCandidateVisibleRows;

        // BeginChild 与 EndChild 必须无条件配对，不能按返回值决定
        ImGui::BeginChild("##CandidateList", ImVec2(0.0f, listHeight));

        for (const auto &candidate : mComponentCandidates)
        {
            if (!mComponentFilter.PassFilter(candidate.displayName.c_str()))
            {
                continue;
            }

            // 一个 game object 上只能挂一个 transform 系组件，已有则置灰，
            // 避免点了之后 addComponent 静默失败
            const bool enabled = !candidate.isTransform
                || gameObject->getTransformNode() == nullptr;

            ImGui::BeginDisabled(!enabled);

            if (ImGui::Selectable(candidate.displayName.c_str()))
            {
                mPendingAddComponent = candidate.fullName;
                ImGui::CloseCurrentPopup();
            }

            ImGui::EndDisabled();
        }

        ImGui::EndChild();
        ImGui::EndPopup();
    }

    //--------------------------------------------------------------------------

    void UIInspectorWindow::collectComponentCandidates()
    {
        mComponentCandidates.clear();

        const RTTRType transformType = RTTRType::get<TransformNode>();
        const RTTRType uuidType = RTTRType::get<UUID>();

        for (const auto &type : RTTRType::get<Component>().get_derived_classes())
        {
            // GameObject::addComponent 是用带 UUID 的构造函数创建组件的，
            // 抽象基类（Component / Light / Bound 等）不会注册该构造函数，
            // 因此这一条判断同时也把不可实例化的类型排除掉了
            if (!type.get_constructor({ uuidType }).is_valid())
            {
                continue;
            }

            ComponentCandidate candidate;
            candidate.fullName = type.get_name().to_string();
            candidate.displayName = toDisplayName(candidate.fullName);
            candidate.isTransform = type.is_derived_from(transformType);

            mComponentCandidates.emplace_back(std::move(candidate));
        }

        std::sort(mComponentCandidates.begin(), mComponentCandidates.end(),
            [](const ComponentCandidate &lhs, const ComponentCandidate &rhs)
            {
                return lhs.displayName < rhs.displayName;
            });
    }

    //--------------------------------------------------------------------------

    void UIInspectorWindow::applyPendingActions()
    {
        const DocumentKey activeDoc = (EditorDocumentManager::getInstancePtr() != nullptr)
            ? DOCUMENT_MGR.getActiveDocument() : DocumentKey{};

        if (!mPendingAddComponent.empty())
        {
            const String name = mPendingAddComponent;
            mPendingAddComponent.clear();

            if (activeDoc.isValid() && EditorEditService::getInstancePtr() != nullptr)
            {
                EDIT_SERVICE.addComponent(activeDoc, mSelectedGameObjectUUID, name);
            }
            else if (mSelectedGameObject != nullptr && mSelectedGameObject->addComponent(name) != nullptr)
            {
                notifySceneModified();
            }
        }

        if (mPendingRemoveComponentUUID != UUID::INVALID)
        {
            const UUID compUUID = mPendingRemoveComponentUUID;
            mPendingRemoveComponentUUID = UUID::INVALID;

            if (activeDoc.isValid() && EditorEditService::getInstancePtr() != nullptr)
            {
                EDIT_SERVICE.removeComponent(activeDoc, mSelectedGameObjectUUID, compUUID);
            }
        }

        if (mPendingResetComponentUUID != UUID::INVALID)
        {
            const UUID compUUID = mPendingResetComponentUUID;
            mPendingResetComponentUUID = UUID::INVALID;

            if (activeDoc.isValid() && EditorEditService::getInstancePtr() != nullptr)
            {
                EDIT_SERVICE.resetComponent(activeDoc, mSelectedGameObjectUUID, compUUID);
            }
        }
    }

    //--------------------------------------------------------------------------

    bool UIInspectorWindow::resetComponent(Component *component)
    {
        const RTTRType type = RTTRType::get(*component);

        // 造一个临时实例来读取各属性的默认值。这里刻意用默认构造函数：只有带 UUID
        // 的构造函数才会把组件登记进 Component 的静态表，默认构造函数不会，所以
        // 临时对象随智能指针析构即可，不会在引擎里留下残留
        RTTRVariant var = type.create();

        bool ok = false;
        Component *raw = var.convert<Component *>(&ok);

        if (!ok || raw == nullptr)
        {
            return false;
        }

        const ComponentPtr defaults = raw;

        RTTRObject dst(*component);
        RTTRObject src(*raw);
        bool changed = false;

        for (auto prop : type.get_properties())
        {
            // UUID 是组件身份，重置掉会切断其它数据对它的引用
            if (prop.get_name() == "UUID")
            {
                continue;
            }

            if (prop.is_readonly())
            {
                continue;
            }

            // 容器属性里放的是结构性数据（如 TransformNode 的 Children 保存了子节点
            // UUID），恢复成默认的空容器会切断场景树。这些属性 inspector 目前也不支持
            // 编辑，等 Phase 4 支持容器编辑后再重新评估要不要放开
            const RTTRType propType = prop.get_type();

            if (propType.is_sequential_container()
                || propType.is_associative_container())
            {
                continue;
            }

            RTTRVariant value = prop.get_value(src);

            if (value.is_valid() && prop.set_value(dst, value))
            {
                changed = true;
            }
        }

        return changed;
    }

    //--------------------------------------------------------------------------

    void UIInspectorWindow::notifySceneModified()
    {
        EventParamModifyScene param(true);
        postEvent(kEvtModifyScene, &param);
    }

    //--------------------------------------------------------------------------
    NS_END
}
