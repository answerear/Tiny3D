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

#ifndef __T3D_RESOURCE_MANAGER_H__
#define __T3D_RESOURCE_MANAGER_H__


#include "T3DTypedef.h"


namespace Tiny3D
{
    /**
     * \brief 资源管理器基类，按 UUID 缓存资源，并用 LUT 按文件名或名称查找非克隆资源
     */
    class T3D_ENGINE_API ResourceManager : public Object
    {
    public:
        /// 默认析构，不调用 unload
        ~ResourceManager() override = default;

        /**
         * \brief 调用 onUnload 后从缓存和 LUT 移除资源
         * \param [in] res : 要卸载的资源；为 nullptr 时失败
         * \return 调用成功返回 T3D_OK；res 为 nullptr 时返回 T3D_ERR_RES_INVALID_OBJECT；onUnload 失败时返回其错误码且不移除缓存
         */
        virtual TResult unload(ResourcePtr res);
        
        /**
         * \brief 清空 UUID 缓存中的资源，并在结束后清空 LUT
         * \return 返回最后一次 unload 的结果；若没有调用过 unload，则返回 T3D_OK
         * \remarks 状态为 kLoaded 的项调用 unload。unload 失败时该项仍留在缓存中，循环无法继续移除它（定义 T3D_DEBUG 时会断言）。其它状态只从 UUID 缓存摘除并记错误日志，不调用 onUnload。不清理 mResToUUIDMap
         */
        virtual TResult unloadAllResources();

        /**
         * \brief 卸载缓存中已加载、且没有其它智能指针持有的资源
         * \return 调用成功返回 T3D_OK
         * \remarks 条件为状态 kLoaded 且 referCount() == 1。对命中项调用 onUnload 后 removeCache，不检查 onUnload 的返回值
         */
        virtual TResult unloadUnused();

        /**
         * \brief 主动清理缓存中底层异步资源已失效（isInvalidated() == true）的条目
         * \return 被驱逐并卸载的条目数量
         */
        size_t purgeInvalidatedResources();

        /**
         * \brief 克隆资源并放入 UUID 缓存
         * \param [in] src : 源资源
         * \return src 为 nullptr 或 insertCache 返回 false 时返回 nullptr；否则返回克隆体
         * \remarks 调用 src->clone() 后把克隆标记设为 true，因此 insertCache 不会写入 LUT。不检查 src->clone() 是否返回 nullptr，也不调用 onCreate
         */
        ResourcePtr clone(ResourcePtr src);

        /**
         * \brief 克隆资源、改名并放入 UUID 缓存
         * \param [in] newName : 写入克隆体的逻辑名称
         * \param [in] src : 源资源
         * \return src 为 nullptr 或 insertCache 返回 false 时返回 nullptr；否则返回克隆体
         * \remarks 先 setName 再标记为克隆体。不检查 src->clone() 是否返回 nullptr，也不调用 onCreate
         */
        ResourcePtr clone(const String &newName, ResourcePtr src);

#if defined (T3D_EDITOR)
        /**
         * \brief 克隆资源、改名，并在入缓存前按需覆盖 UUID
         * \param [in] newName : 写入克隆体的逻辑名称
         * \param [in] src : 源资源
         * \param [in] uuid : 传给 applyCreationUUID；为 UUID::INVALID 时保留克隆生成的 UUID
         * \return src 为 nullptr 或 insertCache 返回 false 时返回 nullptr；否则返回克隆体
         * \remarks 在 insertCache 之前调用 applyCreationUUID。不检查 src->clone() 是否返回 nullptr，也不调用 onCreate
         */
        ResourcePtr clone(const String &newName, ResourcePtr src, const UUID &uuid);
#endif

        /**
         * \brief 按 LUT 键查找已缓存资源，不触发加载
         * \param [in] filename : LUT 键，一般为文件名；文件名为空的资源以逻辑名称作为键
         * \return 找到返回裸指针；未找到返回 nullptr
         * \remarks 克隆体不进入 LUT，本函数找不到它们
         */
        Resource *getResource(const String &filename) const;

        /**
         * \brief 按 UUID 在缓存池中查找资源，不触发加载
         * \param [in] uuid : 资源 UUID
         * \return 找到返回裸指针；未找到返回 nullptr
         */
        Resource *getResource(const UUID &uuid) const;

        // TResult addResource(ResourcePtr res);

    protected:
        /// 默认构造，缓存与 LUT 为空
        ResourceManager() = default;

        /**
         * \brief 按名称取得已缓存资源，否则新建、入缓存并调用 onCreate
         * \param [in] name : 资源名称，同时作为 LUT 查找键
         * \param [in] argc : 传给 newResource 的可变参数个数
         * \param [in] ... : 传给 newResource 的参数
         * \return LUT 命中时返回已有资源；新建成功返回新资源；newResource 返回 nullptr、insertCache 返回 false 或 onCreate 失败时返回 nullptr
         * \remarks onCreate 失败时把状态设为 kUnloaded 并 removeCache。insertCache 返回 false 时直接丢弃对象，不调用 onUnload
         */
        ResourcePtr createResource(const String &name, int32_t argc, ...);

        /**
         * \brief 由派生类按名称和可变参数创建具体资源
         * \param [in] name : 资源名称
         * \param [in] argc : 可变参数个数
         * \param [in] args : 可变参数列表
         * \return 派生类返回的资源；createResource 把 nullptr 视为创建失败
         */
        virtual ResourcePtr newResource(const String &name, int32_t argc, va_list args) = 0;

        /**
         * \brief 在资源入缓存前覆盖其 UUID
         * \param [in] resource : 目标资源；为 nullptr 时不修改
         * \param [in] uuid : 新 UUID；为 UUID::INVALID 时不修改
         * \note 调用方须在 insertCache 之前使用。本函数不检查该资源是否已在缓存中
         */
        void applyCreationUUID(const ResourcePtr &resource, const UUID &uuid);
        
        /**
         * \brief 按文件名取得已缓存资源，否则从档案加载并入缓存
         * \param [in] archive : 读取用的档案；未命中缓存时会传给 loadResource 并被解引用
         * \param [in] filename : LUT 键，也是读档文件名
         * \return LUT 命中时返回已有资源。新对象的 UUID 已在缓存中时卸掉新对象并返回缓存实例。读档失败、insertCache 返回 false 或 onLoad 失败时返回 nullptr
         * \remarks UUID 已缓存时用 emplace 把 filename 映射到缓存对象，并对尚未 onLoad 的新对象调用 onUnload。onLoad 失败时把状态设为 kUnloaded 并 removeCache
         */
        ResourcePtr load(Archive *archive, const String &filename);

        /**
         * \brief 从档案按文件名读取并反序列化资源
         * \param [in] archive : 读取用的档案；函数内会解引用
         * \param [in] filename : 档案中的文件名，成功后写入资源
         * \return 读档且 loadResource(filename, stream) 成功时返回资源；失败时返回 nullptr
         */
        virtual ResourcePtr loadResource(Archive *archive, const String &filename);

        /**
         * \brief 按 UUID 取得已缓存资源，否则从档案加载并以该 UUID 入缓存
         * \param [in] archive : 读取用的档案；未命中缓存时会传给 loadResource 并被解引用
         * \param [in] uuid : 查找和 insertCache 使用的 UUID，不改为资源对象自身的 UUID
         * \return 缓存命中时返回已有资源；读档失败、insertCache 返回 false 或 onLoad 失败时返回 nullptr
         * \remarks onLoad 失败时把状态设为 kUnloaded 并 removeCache。没有按文件名加载时的 UUID 别名合并
         */
        ResourcePtr load(Archive *archive, const UUID &uuid);

        /**
         * \brief 从档案按 UUID 读取并反序列化资源
         * \param [in] archive : 读取用的档案；函数内会解引用
         * \param [in] uuid : 传给 Archive::read 的 UUID
         * \return 读档且 loadResource(DataStream &) 成功时返回资源；失败时返回 nullptr
         * \remarks 反序列化走 loadResource(DataStream &)。回调给出的文件名非空时写入资源
         */
        virtual ResourcePtr loadResource(Archive *archive, const UUID &uuid);
        
        /**
         * \brief 由派生类从数据流反序列化资源，并带上文件名
         * \param [in] filename : 资源文件名
         * \param [in,out] stream : 输入数据流
         * \return 派生类返回的资源；调用方把 nullptr 视为失败
         */
        virtual ResourcePtr loadResource(const String &filename, DataStream &stream) = 0;

        /**
         * \brief 从数据流反序列化资源的默认实现
         * \param [in,out] stream : 输入数据流；本实现不读取
         * \return 返回 nullptr
         * \remarks 触发断言并写警告日志
         */
        virtual ResourcePtr loadResource(DataStream &stream);

        /**
         * \brief 把资源按文件名写入档案，并改用文件名作为 LUT 键
         * \param [in] archive : 目标档案
         * \param [in] filename : 保存文件名
         * \param [in] res : 要保存的资源
         * \return 调用成功返回 T3D_OK；archive 或 res 为 nullptr，或 filename 为空时返回 T3D_ERR_INVALID_PARAM；onSave 或写档失败时返回其错误码
         * \remarks 写档成功后 setFilename(filename)，removeLUT(原逻辑名称)，再 insertLUT。失败时不改文件名和 LUT
         */
        TResult save(Archive *archive, const String &filename, Resource *res);

        /**
         * \brief 把资源按自身 UUID 写入档案
         * \param [in] archive : 目标档案
         * \param [in] res : 要保存的资源，其 UUID 作为写入键
         * \return 调用成功返回 T3D_OK；archive 或 res 为 nullptr 时返回 T3D_ERR_INVALID_PARAM；onSave 或写档失败时返回其错误码
         * \remarks 不修改文件名，也不更新 LUT
         */
        TResult save(Archive *archive, Resource *res);

        /**
         * \brief 由派生类把资源序列化写入数据流
         * \param [in,out] stream : 输出数据流
         * \param [in] res : 要保存的资源
         * \return 派生类的写入结果
         */
        virtual TResult saveResource(DataStream &stream, Resource *res) = 0;

        /**
         * \brief 按 LUT 键查找资源，不触发加载
         * \param [in] filename : LUT 键，一般为文件名；文件名为空的资源以逻辑名称作为键
         * \return 找到返回裸指针；未找到返回 nullptr
         */
        Resource *lookup(const String &filename) const;
        
        /**
         * \brief 按 UUID 在缓存池中查找资源，不触发加载
         * \param [in] uuid : 资源 UUID
         * \return 找到返回裸指针；未找到返回 nullptr
         */
        Resource *lookup(const UUID &uuid) const;
        
        /**
         * \brief 按 UUID 放入缓存池；非克隆资源再写入 LUT
         * \param [in] uuid : 缓存键
         * \param [in] resource : 要缓存的资源；函数内会解引用，调用方须保证非空
         * \return 当前实现始终返回 true
         * \remarks UUID 已存在时写警告日志且不替换缓存池中的原对象，仍会把该指针登记进 mResToUUIDMap（键已存在则不覆盖）。非克隆资源继续 insertLUT，键已存在则不覆盖
         */
        bool insertCache(const UUID &uuid, const ResourcePtr &resource);

        /**
         * \brief 从 UUID 缓存池移除资源；非克隆资源同时从 LUT 移除
         * \param [in] resource : 要移除的资源；函数内会解引用，调用方须保证非空
         * \remarks 非克隆资源在文件名非空时按文件名删 LUT，否则按名称删。不从 mResToUUIDMap 删除对应项
         */
        void removeCache(const ResourcePtr &resource);

        /**
         * \brief 按文件名或名称把资源放入 LUT
         * \param [in] resource : 要索引的资源；函数内会解引用，调用方须保证非空
         * \return 当前实现始终返回 true
         * \remarks 文件名非空时用文件名作键，否则用逻辑名称。键已存在时不覆盖。本函数不检查克隆标记
         */
        bool insertLUT(const ResourcePtr &resource);

        /**
         * \brief 从 LUT 删除指定键
         * \param [in] name : LUT 键
         * \remarks 键不存在时不做任何事
         */
        void removeLUT(const String &name);

    protected:        
        /// LUT：文件名或逻辑名称到资源裸指针
        using ResourcesLookup = TUnorderedMap<String, Resource*>;
        
        /// UUID 到资源智能指针的缓存池
        using ResourcesCache = TUnorderedMap<UUID, ResourcePtr, UUIDHash, UUIDEqual>;

        /// 资源裸指针到其入缓存时所用 UUID
        using ResToUUIDMap = TUnorderedMap<Resource*, UUID>;

        /// 按文件名或名称索引的 LUT
        ResourcesLookup mResourcesLookup {};
        /// UUID 缓存池
        ResourcesCache mResourcesCache {};
        /// 资源对象到入缓存 UUID 的映射；removeCache 不会删除其中的项
        ResToUUIDMap mResToUUIDMap {}; 
    };
}


#endif  /*__T3D_RESOURCE_MANAGER_H__*/
