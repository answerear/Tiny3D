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

#ifndef __T3D_COMMON_ERROR_DEF_H__
#define __T3D_COMMON_ERROR_DEF_H__


#include "T3DMacro.h"


namespace Tiny3D
{
    /**
     * \brief 跨模块共用的错误码。前三项都等于 0，其后没有显式赋值的项依次加 1
     */
    enum CommonErrorCode
    {
        /// 值为 0。T3D_OK 与 T3D_SUCCESS 都等于它
        T3D_ERR_NONE = 0,
        /// 等于 T3D_ERR_NONE。T3D_SUCCEEDED 判断等于它，T3D_FAILED 判断不等于它
        T3D_OK = T3D_ERR_NONE,
        /// 等于 T3D_ERR_NONE，与 T3D_OK 同一数值
        T3D_SUCCESS = T3D_ERR_NONE,
        /// 值为 1。仓库内多处直接返回它，条件由各调用点决定
        T3D_ERR_FAIL,
        /// 仓库内多处直接返回它，条件由各调用点决定
        T3D_ERR_INVALID_POINTER,
        /// TimerService::stopTimer 在 timerID 等于 INVALID_TIMER_ID（即 T3D_INVALID_ID）时返回。该 ID 不在队列里时此函数仍返回 T3D_OK
        T3D_ERR_INVALID_TIMERID,
        /// 仓库内多处直接返回它，条件由各调用点决定
        T3D_ERR_FILE_NOT_EXIST,
        /// ImageCodec::decode(DataStream &) 在 stream.read 得到的长度为 0 时返回，并写错误日志
        T3D_ERR_FILE_DATA_MISSING,
        /// ProjectManager::setupBuiltinAssets 在 Dir::copyDir 复制 builtin 子目录失败时返回。createGamePluginScaffold 在复制 GamePlugin 模板目录失败时返回
        T3D_ERR_COPY_DIR,
        /// CppBuildSystem::shadowCopy 在程序集存在、但 Dir::copy 到影子文件失败时返回
        T3D_ERR_COPY_FILE,
        /// 仓库内多处直接返回它，条件由各调用点决定
        T3D_ERR_OUT_OF_BOUND,
        /// 仓库内多处直接返回它，条件由各调用点决定
        T3D_ERR_NOT_FOUND,
        /// 仓库内多处直接返回它，条件由各调用点决定
        T3D_ERR_DUPLICATED_ITEM,
        /// Window::updateWindow 在 mWindow 为空时返回。Agent::addRenderWindow 与 removeRenderWindow 在 mActiveRHIRenderer 为空时返回。SDLDesktopWindow 的 create、createFrom 以及 SDLMobileWindow::createFrom 在 SDL 视频子系统未初始化时返回。ComputeKernel::dispatchThreads 在活动 RHI 上下文为空时返回。ParticleSystem::record 在活动 RHI 上下文或 mCamera 为空时返回
        T3D_ERR_SYS_NOT_INIT,
        /// TransformNode::removeChild 在 nodeID 等于 UUID::INVALID 时写错误日志并返回
        T3D_ERR_INVALID_ID,
        /// 仓库内多处直接返回它，条件由各调用点决定
        T3D_ERR_INVALID_PARAM,
        /// 已定义。本次在仓库源码中没有找到返回它的语句
        T3D_ERR_INVALID_SIZE,
        /// 仓库内多处直接返回它，条件由各调用点决定
        T3D_ERR_TIMEOUT,
        /// 仓库内多处在未实现路径返回。RHIContext::resizeRenderTexture 与 resizeRenderTarget 的默认函数体返回它。T3D_RHI_UNSUPPORTED 展开后也返回它
        T3D_ERR_NOT_IMPLEMENT,
    };

    /// 展开为 (ret != T3D_OK)。T3D_OK 的值是 0
    #define T3D_FAILED(ret)         (ret != T3D_OK)
    /// 展开为 (ret == T3D_OK)。T3D_OK 的值是 0
    #define T3D_SUCCEEDED(ret)      (ret == T3D_OK)
};

#endif  /*__T3D_COMMON_ERROR_DEF_H__*/
