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


#pragma once


#include "EditorPrerequisites.h"


namespace Tiny3D
{
    NS_BEGIN(Editor)

    /**
     * \brief TinyEditor 内置命令 ID；仅 ID_CMD_NONE 显式赋值，新增项直接插入所属分组
     * \remarks 枚举值只在本次运行中使用，改键持久化仅保存稳定 commandKey（如 "File.Save"）。
     *          ID_CMD_NONE 与 ID_CMD_COUNT 均为哨兵，不是可执行命令。
     */
    enum class EditorCommandID : uint32_t
    {
        ID_CMD_NONE = 0,

        // File
        ID_CMD_FILE_NEW_SCENE,
        ID_CMD_FILE_OPEN_SCENE,
        ID_CMD_FILE_SAVE,
        ID_CMD_FILE_SAVE_AS,
        ID_CMD_FILE_VALIDATE_RUNTIME_BUILD,
        ID_CMD_FILE_EXIT,

        // Edit
        ID_CMD_EDIT_UNDO,
        ID_CMD_EDIT_REDO,
        ID_CMD_EDIT_SELECT_PREFAB_ROOT,
        ID_CMD_EDIT_PREFERENCES,
        ID_CMD_EDIT_SHORTCUTS,

        // Game
        ID_CMD_GAME_PLAY,
        ID_CMD_GAME_PAUSE,
        ID_CMD_GAME_STOP,

        // GameObject
        ID_CMD_GAMEOBJECT_CREATE_EMPTY,
        ID_CMD_SCENE_CREATE_CUBE,
        ID_CMD_SCENE_CREATE_SPHERE,
        ID_CMD_SCENE_CREATE_CAPSULE,
        ID_CMD_SCENE_CREATE_CYLINDER,
        ID_CMD_SCENE_CREATE_QUAD,
        ID_CMD_SCENE_CREATE_PLANE,

        // Scene
        ID_CMD_SCENE_TOOL_VIEW,
        ID_CMD_SCENE_TOOL_MOVE,
        ID_CMD_SCENE_TOOL_ROTATE,
        ID_CMD_SCENE_TOOL_SCALE,
        ID_CMD_SCENE_TOGGLE_SPACE,
        ID_CMD_SCENE_CUT,
        ID_CMD_SCENE_COPY,
        ID_CMD_SCENE_PASTE,
        ID_CMD_SCENE_DUPLICATE,
        ID_CMD_SCENE_DELETE,
        ID_CMD_SCENE_RENAME,
        ID_CMD_SCENE_TOGGLE_ACTIVE_STATE,

        // Asset & Prefab
        ID_CMD_ASSET_CREATE_FOLDER,
        ID_CMD_ASSET_CREATE_CPP_CLASS,
        ID_CMD_ASSET_DELETE,
        ID_CMD_ASSET_RENAME,
        ID_CMD_PREFAB_CREATE,
        ID_CMD_PREFAB_CREATE_VARIANT,
        ID_CMD_PREFAB_EXTRACT,
        ID_CMD_ASSET_OPEN_CPP_PROJECT,
        ID_CMD_ASSET_COMPILE_CPP,

        // Window
        ID_CMD_WINDOW_CONSOLE,
        ID_CMD_WINDOW_GAME,
        ID_CMD_WINDOW_HIERARCHY,
        ID_CMD_WINDOW_INSPECTOR,
        ID_CMD_WINDOW_PROJECT,
        ID_CMD_WINDOW_SCENE,

        // Help
        ID_CMD_HELP_ABOUT,
        ID_CMD_HELP_USER_MANUAL,
        ID_CMD_HELP_API_DOCUMENT,

        ID_CMD_COUNT
    };

    /// 将内置命令枚举安全转为通用 ImCommandID；哨兵或越界值一律返回 ImCommandID::kNone
    constexpr ImCommandID toCommandID(EditorCommandID id)
    {
        return (id > EditorCommandID::ID_CMD_NONE && id < EditorCommandID::ID_CMD_COUNT)
            ? static_cast<ImCommandID>(id)
            : ImCommandID::kNone;
    }

    /// 动态命令 ID 起始值（严格大于内置命令上界，不经 toCommandID 转换）
    constexpr uint32_t kDynamicCommandIDStart = static_cast<uint32_t>(EditorCommandID::ID_CMD_COUNT) + 1;

    /**
     * \brief 编辑器动态命令 ID 分配器（如组件类型或插件命令），检查重复与溢出
     */
    class EditorDynamicCommandAllocator
    {
    public:
        ImCommandID allocate()
        {
            if (mOverflowed)
            {
                return ImCommandID::kNone;
            }

            const uint32_t allocated = mNextID;
            if (mNextID == UINT32_MAX)
            {
                mOverflowed = true;
            }
            else
            {
                ++mNextID;
            }

            return static_cast<ImCommandID>(allocated);
        }

        static constexpr bool isDynamicCommandID(ImCommandID id)
        {
            return static_cast<uint32_t>(id) >= kDynamicCommandIDStart;
        }

    private:
        uint32_t mNextID {kDynamicCommandIDStart};
        bool     mOverflowed {false};
    };

    NS_END
}
