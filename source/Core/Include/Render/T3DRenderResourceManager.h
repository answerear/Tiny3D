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


#ifndef __T3D_RENDER_RESOURCE_MANAGER_H__
#define __T3D_RENDER_RESOURCE_MANAGER_H__


#include "T3DPrerequisites.h"
#include "T3DTypedef.h"
#include "Render/T3DRenderConstant.h"


namespace Tiny3D
{
    /**
     * \brief 渲染资源管理器基类，提供资源加载后回调（postLoad）、卸载前回调（preUnload）及缓存回收与清理模板
     */
    class T3D_ENGINE_API RenderResourceManager : public Object
    {
    public:
        /// 默认析构
        ~RenderResourceManager() override = default;

        /**
         * \brief 回收缓存中不再被外部持有的渲染资源
         * \return 调用成功返回 T3D_OK，具体返回值由派生类实现决定
         */
        virtual TResult GC() = 0;
        
    protected:
        /// 默认构造
        RenderResourceManager() = default;

        /**
         * \brief 资源非空时调用其 onLoad 执行加载
         * \param [in] res : 待加载的渲染资源指针；为 nullptr 时不调用 onLoad
         * \return res 为 nullptr 时返回 false；否则返回 res->onLoad() 的返回值
         */
        bool postLoad(RenderResourcePtr res);

        /**
         * \brief 资源非空时调用其 onUnload 执行卸载
         * \param [in] res : 待卸载的渲染资源指针；为 nullptr 时不调用 onUnload
         * \return res 为 nullptr 时返回 false；否则返回 res->onUnload() 的返回值
         */
        bool preUnload(RenderResourcePtr res);

        /**
         * \brief 遍历缓存容器，对引用计数为 1 的条目尝试卸载并从容器中擦除
         * \tparam CONTAINER_T : 映射容器类型，需支持 begin/end 与 erase(iterator)，且迭代器的 second 可转换为 RenderResourcePtr
         * \param [in,out] container : 待回收的缓存容器；preUnload 返回 true 的条目会被 erase
         * \return 恒返回 T3D_OK
         * \remarks 遍历时先将条目的 second 拷贝到局部 RenderResourcePtr，再判断 referCount() == 1；
         *          当 preUnload 返回 false 时保留该条目并继续遍历
         */
        template<typename CONTAINER_T>
        TResult _GC(CONTAINER_T &container);

        /**
         * \brief 对容器中全部条目依次调用 preUnload 后清空容器
         * \tparam CONTAINER_T : 映射容器类型，需支持 begin/end 与 clear，且迭代器的 second 可转换为 RenderResourcePtr
         * \param [in,out] container : 待清空的缓存容器；逐条调用 preUnload（不检查返回值）后调用 clear
         */
        template<typename CONTAINER_T>
        void clear(CONTAINER_T &container);
    };

    /**
     * \brief 渲染状态（混合、深度/模板、光栅化、采样器）的单例缓存管理器
     */
    class T3D_ENGINE_API RenderStateManager
        : public RenderResourceManager
        , public Singleton<RenderStateManager>
    {
    public:
        /**
         * \brief 创建 RenderStateManager 实例
         * \return 新创建的 RenderStateManager 智能指针
         */
        static RenderStateManagerPtr create();

        /**
         * \brief 按混合状态描述加载或复用缓存中的 BlendState
         * \param [in] desc : 混合状态描述
         * \param [in] hash : 缓存键；为 0 时对 desc 整块内存计算 CRC32
         * \return 缓存命中或加载成功返回 BlendState 智能指针；若新建后 postLoad 返回 false 则移除缓存并返回 nullptr
         */
        BlendStatePtr loadBlendState(const BlendDesc &desc, uint32_t hash = 0);

        /**
         * \brief 按深度/模板状态描述加载或复用缓存中的 DepthStencilState
         * \param [in] desc : 深度/模板状态描述
         * \param [in] hash : 缓存键；为 0 时对 desc 整块内存计算 CRC32
         * \return 缓存命中或加载成功返回 DepthStencilState 智能指针；若新建后 postLoad 返回 false 则移除缓存并返回 nullptr
         */
        DepthStencilStatePtr loadDepthStencilState(const DepthStencilDesc &desc, uint32_t hash = 0);

        /**
         * \brief 按光栅化状态描述加载或复用缓存中的 RasterizerState
         * \param [in] desc : 光栅化状态描述
         * \param [in] hash : 缓存键；为 0 时对 desc 整块内存计算 CRC32
         * \return 缓存命中或加载成功返回 RasterizerState 智能指针；若新建后 postLoad 返回 false 则移除缓存并返回 nullptr
         */
        RasterizerStatePtr loadRasterizerState(const RasterizerDesc &desc, uint32_t hash = 0);

        /**
         * \brief 按采样器描述加载或复用缓存中的 SamplerState
         * \param [in] desc : 采样器描述
         * \param [in] hash : 缓存键；为 0 时对 desc 整块内存计算 CRC32
         * \return 缓存命中或加载成功返回 SamplerState 智能指针；若新建后 postLoad 返回 false 则移除缓存并返回 nullptr
         */
        SamplerStatePtr loadSamplerState(const SamplerDesc &desc, uint32_t hash = 0);
        
        /**
         * \brief 依次对混合、深度/模板、光栅化与采样器四类状态缓存执行 _GC
         * \return 调用成功返回 T3D_OK；若某一步 _GC 失败则中断并返回该错误码
         */
        TResult GC() override;
        
    protected:
        /// 默认构造
        RenderStateManager() = default;

        /// 析构时依次调用 clear 清空四类状态缓存
        ~RenderStateManager() override;
        
        /// 渲染状态缓存映射表类型（键为 CRC32 哈希）
        using StateCache = TMap<uint32_t, RenderResourcePtr>;

        /**
         * \brief 通用状态加载：缓存命中则直接复用，否则创建并调用 postLoad
         * \tparam STATE_TYPE : 状态资源类型，需提供静态 create(desc, code)
         * \tparam DESC_TYPE : 状态描述类型
         * \param [in,out] states : 目标状态缓存容器
         * \param [in] desc : 状态描述
         * \param [in] hash : 缓存键；为 0 时对 desc 整块内存计算 CRC32
         * \return 缓存命中或加载成功返回状态资源智能指针；postLoad 返回 false 时从缓存移除并返回 nullptr
         */
        template<typename STATE_TYPE, typename DESC_TYPE> 
        SmartPtr<STATE_TYPE> loadState(StateCache &states, const DESC_TYPE &desc, uint32_t hash = 0);

        /// 混合状态缓存（键为 CRC32 哈希）
        StateCache  mBlendStates {};
        /// 深度/模板状态缓存（键为 CRC32 哈希）
        StateCache  mDepthStencilStates {};
        /// 光栅化状态缓存（键为 CRC32 哈希）
        StateCache  mRasterizerStates {};
        /// 采样器状态缓存（键为 CRC32 哈希）
        StateCache  mSamplerStates {};
    };

    #define T3D_RENDER_STATE_MGR (RenderStateManager::getInstance())

    T3D_EXTERN_SINGLETON(RenderStateManager)

    /**
     * \brief 渲染缓冲（顶点、索引、像素、常量、结构化缓冲）与顶点声明的单例缓存管理器
     */
    class T3D_ENGINE_API RenderBufferManager
        : public RenderResourceManager
        , public Singleton<RenderBufferManager>
    {
    public:
        /**
         * \brief 创建 RenderBufferManager 实例
         * \return 新创建的 RenderBufferManager 智能指针
         */
        static RenderBufferManagerPtr create();

        /**
         * \brief 按属性数组哈希加载或复用缓存中的顶点声明
         * \param [in] attributes : 顶点属性数组，用于创建声明并计算 CRC32 缓存键
         * \param [in] vertexShader : 关联的顶点着色器变体，可为 nullptr（不参与哈希键计算）
         * \return 缓存命中或加载成功返回 VertexDeclaration 智能指针；postLoad 返回 false 时从缓存移除并返回 nullptr
         * \remarks 先创建临时声明并按 attributes 计算 hash() 查表，命中则复用已有条目；未命中时入表并调用 postLoad
         */
        VertexDeclarationPtr addVertexDeclaration(const VertexAttributes &attributes, ShaderVariant *vertexShader);
        
        /**
         * \brief 按 UUID 加载或复用顶点缓冲（附加 GPU 访问权限为 kGPUNone）
         * \param [in] vertexSize : 单个顶点字节数
         * \param [in] vertexCount : 顶点数量
         * \param [in] buffer : 初始 CPU 数据
         * \param [in] memType : 内存驻留类型
         * \param [in] usage : 缓冲用途
         * \param [in] accMode : CPU 访问模式
         * \param [in] uuid : 缓存键；传入 UUID::INVALID 时自动调用 UUID::generate 生成
         * \return 缓存命中或加载成功返回 VertexBuffer 智能指针；postLoad 返回 false 时从缓存移除并返回 nullptr
         */
        VertexBufferPtr loadVertexBuffer(uint32_t vertexSize, uint32_t vertexCount, 
            const Buffer &buffer, MemoryType memType, Usage usage, uint32_t accMode, const UUID &uuid = UUID::INVALID);

        /**
         * \brief 按 UUID 加载或复用带附加 GPU 访问权限的顶点缓冲
         * \param [in] vertexSize : 单个顶点字节数
         * \param [in] vertexCount : 顶点数量
         * \param [in] buffer : 初始 CPU 数据
         * \param [in] memType : 内存驻留类型
         * \param [in] usage : 缓冲用途
         * \param [in] accMode : CPU 访问模式
         * \param [in] gpuAccess : GPU 侧附加访问权限（GPUAccessFlags 组合）
         * \param [in] uuid : 缓存键；传入 UUID::INVALID 时自动调用 UUID::generate 生成
         * \return 缓存命中或加载成功返回 VertexBuffer 智能指针；postLoad 返回 false 时从缓存移除并返回 nullptr
         */
        VertexBufferPtr loadVertexBuffer(uint32_t vertexSize, uint32_t vertexCount,
            const Buffer &buffer, MemoryType memType, Usage usage, uint32_t accMode, uint32_t gpuAccess, const UUID &uuid = UUID::INVALID);

        /**
         * \brief 按 UUID 加载或复用索引缓冲（附加 GPU 访问权限为 kGPUNone）
         * \param [in] indexType : 索引类型
         * \param [in] indexCount : 索引数量
         * \param [in] buffer : 初始 CPU 数据
         * \param [in] memType : 内存驻留类型
         * \param [in] usage : 缓冲用途
         * \param [in] accMode : CPU 访问模式
         * \param [in] uuid : 缓存键；传入 UUID::INVALID 时自动调用 UUID::generate 生成
         * \return 缓存命中或加载成功返回 IndexBuffer 智能指针；postLoad 返回 false 时从缓存移除并返回 nullptr
         */
        IndexBufferPtr loadIndexBuffer(IndexType indexType, uint32_t indexCount,
            const Buffer &buffer, MemoryType memType, Usage usage, uint32_t accMode, const UUID &uuid = UUID::INVALID);

        /**
         * \brief 按 UUID 加载或复用带附加 GPU 访问权限的索引缓冲
         * \param [in] indexType : 索引类型
         * \param [in] indexCount : 索引数量
         * \param [in] buffer : 初始 CPU 数据
         * \param [in] memType : 内存驻留类型
         * \param [in] usage : 缓冲用途
         * \param [in] accMode : CPU 访问模式
         * \param [in] gpuAccess : GPU 侧附加访问权限（GPUAccessFlags 组合）
         * \param [in] uuid : 缓存键；传入 UUID::INVALID 时自动调用 UUID::generate 生成
         * \return 缓存命中或加载成功返回 IndexBuffer 智能指针；postLoad 返回 false 时从缓存移除并返回 nullptr
         */
        IndexBufferPtr loadIndexBuffer(IndexType indexType, uint32_t indexCount,
            const Buffer &buffer, MemoryType memType, Usage usage, uint32_t accMode, uint32_t gpuAccess, const UUID &uuid = UUID::INVALID);

        /**
         * \brief 按 UUID 加载或复用常量缓冲
         * \param [in] name : 常量缓冲名称；若返回缓冲的调试名为空，会同步调用 setDebugName 设为该名称
         * \param [in] binding : 着色器绑定槽
         * \param [in] buffer : 初始 CPU 数据
         * \param [in] memType : 内存驻留类型
         * \param [in] usage : 缓冲用途
         * \param [in] accMode : CPU 访问模式
         * \param [in] uuid : 缓存键；传入 UUID::INVALID 时自动调用 UUID::generate 生成
         * \return 缓存命中或加载成功返回 ConstantBuffer 智能指针；postLoad 返回 false 时从缓存移除并返回 nullptr
         */
        ConstantBufferPtr loadConstantBuffer(const String &name, uint32_t binding, const Buffer &buffer, MemoryType memType, Usage usage, uint32_t accMode, const UUID &uuid = UUID::INVALID);

        /**
         * \brief 按 UUID 加载或复用一维像素缓冲
         * \param [in] desc : 一维像素缓冲描述指针（调用方需保证非空，由 PixelBuffer1D::create 保存）
         * \param [in] memType : 内存驻留类型
         * \param [in] usage : 缓冲用途
         * \param [in] accMode : CPU 访问模式
         * \param [in] uuid : 缓存键；传入 UUID::INVALID 时自动调用 UUID::generate 生成
         * \return 缓存命中或加载成功返回 PixelBuffer1D 智能指针；postLoad 返回 false 时从缓存移除并返回 nullptr
         */
        PixelBuffer1DPtr loadPixelBuffer1D(PixelBuffer1DDesc *desc, MemoryType memType, Usage usage, uint32_t accMode, const UUID &uuid = UUID::INVALID);
        
        /**
         * \brief 按 UUID 加载或复用普通二维像素缓冲（isRenderTexture 为 false）
         * \param [in] desc : 二维像素缓冲描述指针（调用方需保证非空，由 PixelBuffer2D::create 保存）
         * \param [in] memType : 内存驻留类型
         * \param [in] usage : 缓冲用途
         * \param [in] accMode : CPU 访问模式
         * \param [in] uuid : 缓存键；传入 UUID::INVALID 时自动调用 UUID::generate 生成
         * \return 缓存命中或加载成功返回 PixelBuffer2D 智能指针；postLoad 返回 false 时从缓存移除并返回 nullptr
         */
        PixelBuffer2DPtr loadPixelBuffer2D(PixelBuffer2DDesc *desc, MemoryType memType, Usage usage, uint32_t accMode, const UUID &uuid = UUID::INVALID);
        
        /**
         * \brief 按 UUID 加载或复用三维像素缓冲
         * \param [in] desc : 三维像素缓冲描述指针（调用方需保证非空，由 PixelBuffer3D::create 保存）
         * \param [in] memType : 内存驻留类型
         * \param [in] usage : 缓冲用途
         * \param [in] accMode : CPU 访问模式
         * \param [in] uuid : 缓存键；传入 UUID::INVALID 时自动调用 UUID::generate 生成
         * \return 缓存命中或加载成功返回 PixelBuffer3D 智能指针；postLoad 返回 false 时从缓存移除并返回 nullptr
         */
        PixelBuffer3DPtr loadPixelBuffer3D(PixelBuffer3DDesc *desc, MemoryType memType, Usage usage, uint32_t accMode, const UUID &uuid = UUID::INVALID);

        /**
         * \brief 按 UUID 加载或复用立方体贴图像素缓冲
         * \param [in] desc : 二维像素缓冲描述指针（调用方需保证非空，由 PixelBufferCubemap::create 保存）
         * \param [in] memType : 内存驻留类型
         * \param [in] usage : 缓冲用途
         * \param [in] accMode : CPU 访问模式
         * \param [in] uuid : 缓存键；传入 UUID::INVALID 时自动调用 UUID::generate 生成
         * \return 缓存命中或加载成功返回 PixelBufferCubemap 智能指针；postLoad 返回 false 时从缓存移除并返回 nullptr
         */
        PixelBufferCubemapPtr loadPixelBufferCubemap(PixelBuffer2DDesc *desc, MemoryType memType, Usage usage, uint32_t accMode, const UUID &uuid = UUID::INVALID);

        /**
         * \brief 按 UUID 加载或复用渲染纹理像素缓冲（PixelBuffer2D，isRenderTexture 为 true）
         * \param [in] desc : 二维像素缓冲描述指针（调用方需保证非空，由 PixelBuffer2D::create 保存）
         * \param [in] memType : 内存驻留类型
         * \param [in] usage : 缓冲用途
         * \param [in] accMode : CPU 访问模式
         * \param [in] uuid : 缓存键；传入 UUID::INVALID 时自动调用 UUID::generate 生成
         * \return 缓存命中或加载成功返回 PixelBuffer2D 智能指针；postLoad 返回 false 时从缓存移除并返回 nullptr
         */
        PixelBuffer2DPtr loadRenderTexture(PixelBuffer2DDesc *desc, MemoryType memType, Usage usage, uint32_t accMode, const UUID &uuid = UUID::INVALID);

        /**
         * \brief 按 UUID 加载或复用结构化缓冲
         * \param [in] desc : 结构化缓冲描述，内部经 StructuredBuffer::validateDescriptor 校验
         * \param [in] memType : 内存驻留类型
         * \param [in] usage : 缓冲用途；非 Usage::kStatic 时基类构造会移除 gpuAccess 中的 kGPUUnorderedAccess
         * \param [in] accMode : CPU 访问模式
         * \param [in] gpuAccess : GPU 侧附加访问权限（GPUAccessFlags 组合）
         * \param [in] uuid : 缓存键；传入 UUID::INVALID 时自动调用 UUID::generate 生成
         * \return 缓存命中或加载成功返回 StructuredBuffer 智能指针；描述校验失败或 postLoad 返回 false 时从缓存移除并返回 nullptr
         */
        StructuredBufferPtr loadStructuredBuffer(const StructuredBufferDesc &desc, MemoryType memType,
            Usage usage, uint32_t accMode, uint32_t gpuAccess, const UUID &uuid = UUID::INVALID);
        
        /**
         * \brief 依次对顶点声明及顶点、索引、像素、常量、结构化五类缓冲缓存执行 _GC
         * \return 调用成功返回 T3D_OK；若某一步 _GC 失败则中断并返回该错误码
         */
        TResult GC() override;
        
    protected:
        /// 默认构造
        RenderBufferManager() = default;

        /// 析构时依次调用 clear 清空五类缓冲缓存与顶点声明缓存
        ~RenderBufferManager() override;

        /// 渲染缓冲缓存映射表类型（键为 UUID）
        using BufferCache = TMap<UUID, RenderBufferPtr>;
        
        /**
         * \brief 通用缓冲加载：UUID 命中缓存则复用，否则调用 creator 创建并执行 postLoad
         * \tparam BUFFER_TYPE : 具体渲染缓冲类型
         * \tparam CREATOR : 创建缓冲的可调用对象类型
         * \tparam ARGS : 传递给 creator 的参数包类型
         * \param [in,out] buffers : 目标缓冲缓存容器
         * \param [in] uuid : 缓存键
         * \param [in] creator : 创建缓冲对象的可调用对象
         * \param [in] args : 转发给 creator 的参数列表
         * \return 缓存命中或加载成功返回 BUFFER_TYPE 智能指针；creator 返回 nullptr 或 postLoad 返回 false 时从缓存移除并返回 nullptr
         */
        template<typename BUFFER_TYPE, typename CREATOR, typename ...ARGS>
        SmartPtr<BUFFER_TYPE> loadBuffer(BufferCache &buffers, const UUID &uuid, CREATOR creator, ARGS ...args);

        /// 顶点声明缓存映射表类型（键为属性 CRC32 哈希）
        using VertexDeclarations = TMap<uint32_t, VertexDeclarationPtr>;

        /// 顶点缓冲缓存（键为 UUID）
        BufferCache mVBufferCache {};
        /// 索引缓冲缓存（键为 UUID）
        BufferCache mIBufferCache {};
        /// 像素缓冲缓存（键为 UUID）
        BufferCache mPBufferCache {};
        /// 常量缓冲缓存（键为 UUID）
        BufferCache mCBufferCache {};
        /// 结构化缓冲缓存（键为 UUID）
        BufferCache mSBufferCache {};
        /// 顶点声明缓存（键为属性 CRC32 哈希）
        VertexDeclarations  mVertexDeclarations {};
    };

    #define T3D_RENDER_BUFFER_MGR   (RenderBufferManager::getInstance())

    T3D_EXTERN_SINGLETON(RenderBufferManager)


    /**
     * \brief 渲染目标管理器占位单例（当前 GC 为空操作）
     */
    class T3D_ENGINE_API RenderTargetManager
        : public RenderResourceManager
        , public Singleton<RenderTargetManager>
    {
    public:
        /**
         * \brief 创建 RenderTargetManager 实例
         * \return 新创建的 RenderTargetManager 智能指针
         */
        static RenderTargetManagerPtr create();

        /**
         * \brief 回收渲染目标资源（当前为空操作）
         * \return 恒返回 T3D_OK
         */
        TResult GC() override;
        
    protected:
        /// 默认构造
        RenderTargetManager() = default;

        /// 默认析构
        ~RenderTargetManager() override = default;
    };

    T3D_EXTERN_SINGLETON(RenderTargetManager)
}


#endif  /*__T3D_RENDER_RESOURCE_MANAGER_H__*/
