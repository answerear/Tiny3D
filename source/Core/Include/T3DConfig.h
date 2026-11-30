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

#ifndef __T3D_CONFIG_H__
#define __T3D_CONFIG_H__


#include "T3DPrerequisites.h"


namespace Tiny3D
{
    /**
     * \brief 编译期整数常量，值为 8
     */
    #define T3D_MAX_MULTIPLE_RENDER_TARGETS     8

    /**
     * \brief 编译期整数常量，值为 8
     */
    #define T3D_MAX_SIMULTANEOUS_LIGHTS         8

#if !defined (T3D_ENABLE_RHI_THREAD)
    /**
     * \brief 是否在独立线程上执行 RHI 命令
     * \remarks 未预先定义时本头定义为 0。
     *          非 0 时 Agent::initRenderThread 在 RHIThread::create 之后调用 mRHIThread.start，线程名为 "RHIThread"。
     *          beginFrame 会 resume 该线程；flushRHICommands 在 runnable 已创建且仍在运行时 resume 并等待。
     *          为 0 时这些代码块不参与编译，initRenderThread 不调用 start，打一条禁用日志后返回 T3D_OK。
     */
    #define T3D_ENABLE_RHI_THREAD               0
#endif

#if !defined (T3D_ENABLE_RHI_DEBUG_ANNOTATION)
    /**
     * \brief 是否把调试分组、标记和资源名转发到 RHI
     * \remarks 未预先定义时本头定义为 1。
     *          为 0 时 T3DRHIContext.h 里的 T3D_RHI_DEBUG_GROUP、T3D_RHI_DEBUG_GROUP_BEGIN、
     *          T3D_RHI_DEBUG_GROUP_END、T3D_RHI_DEBUG_MARKER 展开为空。
     *          RenderResource::setDebugName 仍会记下名称；只有非 0 时，且已有 RHI 资源、
     *          名称非空、当前 RHIContext 非空，才会调用 RHIContext::setDebugName。
     */
    #define T3D_ENABLE_RHI_DEBUG_ANNOTATION     1
#endif

    /**
     * \brief 坐标系手性开关，本头取值为 0
     * \remarks 预处理条件非 0 时走右手系，为 0 时走左手系。
     *          Camera::lookAt 分别调用 Matrix3::lookAt_RH / lookAt_LH。
     *          ForwardRenderPipeline 构造方向光阴影的 view / orthographic 时同样分支。
     *          RasterizerDesc::FrontAnticlockwise 的默认值在非 0 时为 true，为 0 时为 false。
     */
    #define T3D_COORDINATION_RH                 0

    /**
     * \brief 单个顶点的蒙皮权重与骨骼索引槽位数，值为 4
     * \remarks 网格导入与内置几何按该长度写入权重和索引；
     *          AnimationPlayer 的 CPU 蒙皮循环也按该次数累加。
     */
    #define T3D_MAX_BLEND_BONES                 4

    /**
     * \brief 一套骨骼姿势、关键帧游标和蒙皮矩阵数组的长度上限，值为 200
     * \remarks SkeletonPose::bones 以及 AnimationPlayer::ClipState 的 frameT / frameO / frameS
     *          都是这个长度。采样时骨骼数量会被钳制到不超过该值。
     */
    #define T3D_MAX_SKIN_BONES                  200

    /**
     * \brief 编译期整数常量，值为 16
     * \remarks 网格导入器把它用作单个网格纹理坐标集数组的长度。
     */
    #define T3D_MAX_TEXTURE_LEVEL               16
}


#endif    /*__T3D_CONFIG_H__*/
