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


#ifndef __T3D_METAL_QUERY_H__
#define __T3D_METAL_QUERY_H__


#include "T3DMetalPrerequisites.h"


namespace Tiny3D
{
    /**
     * \brief Metal GPU 查询对象（支持 kOcclusion / kBinaryOcclusion / kTimestamp）
     * \remarks Metal 的 visibilityResultBuffer 与 MTLCounterSampleBuffer 按在途帧槽管理，
     *          每次发起的槽位索引、命令缓冲与序号均保存在帧内发起记录中，避免覆盖在途结果。
     *          本类通过 mLastPublishedOrder 在串行发布路径上过滤迟到的旧序号。
     */
    class MetalQuery : public RHIQuery
    {
    public:
        static MetalQueryPtr create(QueryType type, const void *deviceTag, void *nativeObject = nullptr);

        ~MetalQuery() override;

        void *getNativeObject() const override;

        void setNativeObject(void *nativeObject) { mNativeObject = nativeObject; }

        const void *getDeviceTag() const { return mDeviceTag; }

        /// 串行发布路径读取最近一次已发布的单调发起序（仅在串行发布路径访问）
        uint64_t getLastPublishedOrder() const { return mLastPublishedOrder; }

        /// 串行发布路径更新最近一次已发布的单调发起序（仅在串行发布路径访问）
        void setLastPublishedOrder(uint64_t order) { mLastPublishedOrder = order; }

    protected:
        MetalQuery(QueryType type, const void *deviceTag, void *nativeObject);

        const void *mDeviceTag {nullptr};
        void       *mNativeObject {nullptr};
        uint64_t    mLastPublishedOrder {0};
    };
}


#endif  /*__T3D_METAL_QUERY_H__*/
