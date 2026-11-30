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

#ifndef __T3D_PREFAB_UTILITY_H__
#define __T3D_PREFAB_UTILITY_H__


#include "T3DPrerequisites.h"
#include "T3DTypedef.h"


namespace Tiny3D
{
#if defined(T3D_EDITOR)
    /**
     * \brief 编辑器侧创建 Prefab / Variant，以及进出 Prefab Mode 隔离编辑
     */
    class T3D_ENGINE_API PrefabUtility
    {
    public:
        /**
         * \brief 从场景物体创建并保存 Prefab 资产，再把原物体转成带 PrefabInstance 的链接实例
         * \param [in] root : 作为 Prefab 根的场景 GameObject；为 nullptr 时返回 nullptr
         * \param [in] prefabPath : 资产保存路径；为空时返回 nullptr
         * \return 创建并保存成功返回新 Prefab；root 或路径无效、创建或保存失败时返回 nullptr
         * \remarks 保存成功后在 root 上取得或添加 PrefabInstance，层级内每个 GameObject 与非空 Component 都以自身 UUID 同时作为模板 UUID 和实例对象，并清空覆盖。PrefabInstance 未能挂上时仍返回已保存的 Prefab
         */
        static PrefabPtr createPrefab(GameObject *root, const String &prefabPath);

        /**
         * \brief 以基 Prefab 不挂链接的克隆根创建 Variant 资产，写入基 Prefab UUID 并保存
         * \param [in] basePrefab : 基 Prefab；为 nullptr 时返回 nullptr
         * \param [in] variantPath : Variant 保存路径；为空时返回 nullptr
         * \return 创建并保存成功返回新 Variant；基 Prefab 或路径无效、克隆根为空、创建或保存失败时返回 nullptr
         */
        static PrefabPtr createPrefabVariant(Prefab *basePrefab, const String &variantPath);

        /**
         * \brief 从给定节点沿父 TransformNode 向上查找第一个带 PrefabInstance 的 GameObject
         * \param [in] go : 起始节点；为 nullptr 时返回 nullptr
         * \return 找到的 Prefab 根；自身和祖先都没有 PrefabInstance，或中途没有 TransformNode / 父节点时返回 nullptr
         */
        static GameObject *getPrefabRoot(GameObject *go);

        /**
         * \brief 进入 Prefab Mode：把 Prefab 不挂链接的克隆放进临时场景并设为当前场景
         * \param [in] prefab : 要隔离编辑的 Prefab；为 nullptr 或其根 GameObject 为 nullptr 时失败
         * \return 调用成功返回 T3D_OK；参数无效返回 T3D_ERR_INVALID_PARAM；创建临时场景或克隆失败返回 T3D_ERR_FAIL
         * \remarks 层级中的 GameObject 都会加入临时场景；根与场景根都有 TransformNode 时，根会挂到场景根下
         * \note 若已处于 Prefab Mode，会先不保存地退出。临时场景名为 "__PrefabMode__"。克隆失败时已创建的临时场景不会在本函数内卸掉
         */
        static TResult enterPrefabMode(Prefab *prefab);

        /**
         * \brief 退出 Prefab Mode：按需把隔离编辑根写回并保存，然后卸掉临时场景并清空状态
         * \param [in] save : 为 true 且当前 Prefab 与根对象都非空时，先把根设回 Prefab 并保存
         * \return 未处于 Prefab Mode 时返回 T3D_OK；执行了保存时返回保存结果，否则返回 T3D_OK
         * \remarks 保存路径优先用 Prefab 的 filename，为空则用 name。无论保存是否成功都会清空隔离编辑状态并卸载临时场景
         */
        static TResult exitPrefabMode(bool save);

        /**
         * \brief 是否处于 Prefab Mode
         * \return 已记录正在编辑的 Prefab 时返回 true，否则返回 false
         */
        static bool isInPrefabMode();

        /**
         * \brief 返回 Prefab Mode 正在编辑的 Prefab
         * \return 已进入时返回该 Prefab；未进入时返回 nullptr
         */
        static Prefab *getPrefabModePrefab();
    };
#endif
}


#endif  /*__T3D_PREFAB_UTILITY_H__*/