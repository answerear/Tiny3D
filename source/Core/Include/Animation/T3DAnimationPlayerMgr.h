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

#ifndef __T3D_ANIMATION_PLAYER_MGR_H__
#define __T3D_ANIMATION_PLAYER_MGR_H__


#include "T3DPrerequisites.h"
#include "T3DTypedef.h"


namespace Tiny3D
{
    /**
     * \brief 登记 AnimationPlayer，并在 update 里对它们蒙皮、再执行延迟移除
     * \remarks 构造时基类 Singleton 会把本对象记为当前实例。本类不调用 AnimationPlayer::updateAnimation
     */
    class T3D_ENGINE_API AnimationPlayerMgr final
        : public Singleton<AnimationPlayerMgr>
        , public Object 
    {
    public:
        /**
         * \brief 新建 AnimationPlayerMgr
         * \return 新建对象的 AnimationPlayerMgrPtr。构造过程中会登记为 Singleton 实例
         */
        static AnimationPlayerMgrPtr create();

        /**
         * \brief 析构。函数体为空，基类 Singleton 析构时清空实例指针
         */
        ~AnimationPlayerMgr() override;

        /**
         * \brief 按指针把播放器放入 mPlayers
         * \param [in] player : 同时作为映射的键和值。不额外校验是否为 nullptr
         * \return 新插入返回 T3D_OK；该键已在映射中返回 T3D_ERR_DUPLICATED_ITEM；emplace 未插入返回 T3D_ERR_FAIL
         */
        TResult addPlayer(AnimationPlayer *player);

        /**
         * \brief 把仍在 mPlayers 中的播放器追加到待移除队列
         * \param [in] player : 用作映射键的播放器指针。不额外校验是否为 nullptr
         * \return 找到则返回 T3D_OK；映射中没有则返回 T3D_ERR_NOT_FOUND
         * \note 不立刻从 mPlayers 删除。追加时构造 AnimationPlayerPtr 并增加引用。
         *       只要映射里还有该键，重复调用会再追加一条
         */
        TResult removePlayer(AnimationPlayer *player);

        /**
         * \brief 立刻从 mPlayers 删除该键
         * \param [in] player : 要删除的播放器指针
         * \return 删除成功返回 T3D_OK；映射中没有则返回 T3D_ERR_NOT_FOUND
         * \note 不修改待移除队列，也不改播放器自身的播放状态
         */
        TResult deletePlayer(AnimationPlayer *player);

        /**
         * \brief 清空 mPlayers
         * \note 不清空 mWaitingRemovePlayers，也不改各个播放器的播放状态
         */
        void removeAllPlayers();
        
        /**
         * \brief 先对 mPlayers 里每个播放器调用 skinning，再处理待移除队列
         * \note 不调用 AnimationPlayer::updateAnimation
         */
        void update();
        
    protected:
        /**
         * \brief 构造管理器。函数体为空；基类 Singleton 把 this 记为当前实例，调试构建下若已有实例则断言
         */
        AnimationPlayerMgr();

        /// 对 mPlayers 的每个值调用 AnimationPlayer::skinning
        void skinning();

        /**
         * \brief 对待移除队列逐个调用 deletePlayer，然后清空该队列
         * \note deletePlayer 返回未找到时仍继续处理其余项，最后照样清空队列
         */
        void deleteAllPlayers();

    protected:
        /// 已登记播放器。键是 AnimationPlayer*，值是指向同一对象的 AnimationPlayerPtr
        AnimationPlayers    mPlayers {};

        using WaitingForRemoveAnimationPlayers = TArray<AnimationPlayerPtr>;
        /// removePlayer 追加的延迟删除队列，由 update 里的 deleteAllPlayers 消化
        WaitingForRemoveAnimationPlayers mWaitingRemovePlayers {};
    };

    #define T3D_ANIMATION_PLAYER_MGR    (AnimationPlayerMgr::getInstance())

    T3D_EXTERN_SINGLETON(AnimationPlayerMgr)
}


#endif    /*__T3D_ANIMATION_PLAYER_MGR_H__*/
