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


#ifndef __T3D_COMPOSITE_ARCHIVE_H__
#define __T3D_COMPOSITE_ARCHIVE_H__


#include "Kernel/T3DArchive.h"


namespace Tiny3D
{
    /**
     * \brief 聚合档案：将多个子档案按优先级组成搜索链，对上层呈单一 Archive 接口
     * \remarks
     *   - exists / read 按 mEntries 顺序委托。mount 按 priority 升序插入，数值越小越靠前。
     *   - read 跳过空子档案，遇到 T3D_OK 立即返回；都没成功时返回最后一次实际调用的错误码，没有调用过则返回 T3D_ERR_FILE_NOT_EXIST。
     *   - write 只写 mEntries 首项。空链、首项为空或 isWritable 为 false 时断言并返回 T3D_ERR_NOT_WRAITABLE_FILE。
     */
    class T3D_ENGINE_API CompositeArchive : public Archive
    {
    public:
        /// 档案类型字符串，值为 "Composite"
        static const char * const ARCHIVE_TYPE;

        /**
         * \brief 创建聚合档案
         * \param [in] name : 档案名称，默认 "Composite"
         * \param [in] mode : 访问模式，默认 kRead
         * \return 新聚合档案智能指针
         */
        static CompositeArchivePtr create(const String &name = "Composite",
            AccessMode mode = AccessMode::kRead);

        /**
         * \brief 析构时清空搜索链（unmountAll）
         */
        ~CompositeArchive() override;

        /**
         * \brief 按 priority 升序插入子档案。不检查是否已经挂过同一指针
         * \param [in] archive : 子档案。为 nullptr 时打错误日志并返回
         * \param [in] priority : 插入位置按数值升序；已有项的 priority 小于等于本次值时排在本次之前
         */
        void mount(Archive *archive, int32_t priority);

        /**
         * \brief 按指针相等移除第一个匹配的子档案
         * \param [in] archive : 要卸载的子档案。没有匹配项时不修改列表
         */
        void unmount(Archive *archive);

        /// 清空搜索链上全部子档案
        void unmountAll();

        /// 返回搜索链上子档案数量
        size_t getArchiveCount() const { return mEntries.size(); }

        /// 搜索链是否为空
        bool isEmpty() const { return mEntries.empty(); }

        /**
         * \brief 返回 ARCHIVE_TYPE（"Composite"）
         * \return 类型字符串
         */
        String getArchiveType() const override;

        /**
         * \brief 返回 getName() 作为路径
         * \return 档案名称
         */
        String getPath() const override;

        /**
         * \brief 用当前名称和访问模式 create 一份新对象，再按原 priority 克隆并 mount 非空子档案
         * \return 新的 CompositeArchive。子档案 clone 得到空指针时，mount 会打日志并忽略该项
         */
        ArchivePtr clone() const override;

        /**
         * \brief 按列表顺序查询子档案，跳过空指针，任一 exists 为 true 即返回
         * \param [in] name : 传给子档案 exists 的名称
         * \return 有子档案报告存在返回 true，否则返回 false
         */
        bool exists(const String &name) const override;

        /// 返回第一个报告条目存在的子档案。未命中返回空；卸载后不可继续使用该指针。
        const Archive *findSource(const String &name) const;

        /**
         * \brief 按列表顺序把 name 交给子档案 read，跳过空指针，得到 T3D_OK 即返回
         * \param [in] name : 传给子档案的条目名
         * \param [in] callback : 原样传给子档案
         * \param [in] userData : 原样传给子档案
         * \return 某个子档案返回 T3D_OK 时返回 T3D_OK。否则返回最后一次实际调用的错误码；列表为空或全是空指针时返回 T3D_ERR_FILE_NOT_EXIST
         */
        TResult read(const String &name, const ArchiveReadCallback &callback,
            void *userData) override;

        /**
         * \brief 写入列表首项
         * \param [in] name : 传给首项 write 的条目名；空链时只用于错误日志
         * \param [in] callback : 原样传给首项
         * \param [in] userData : 原样传给首项
         * \return 首项可写时返回其 write 的结果。列表为空、首项为空或未带 kAppend / kTruncate 时断言并返回 T3D_ERR_NOT_WRAITABLE_FILE
         */
        TResult write(const String &name, const ArchiveWriteCallback &callback,
            void *userData) override;

        /**
         * \brief 按列表顺序把 uuid 交给子档案 read，跳过空指针，得到 T3D_OK 即返回
         * \param [in] uuid : 传给子档案的 UUID
         * \param [in] callback : 原样传给子档案
         * \param [in] userData : 原样传给子档案
         * \return 某个子档案返回 T3D_OK 时返回 T3D_OK。否则返回最后一次实际调用的错误码；列表为空或全是空指针时返回 T3D_ERR_FILE_NOT_EXIST
         */
        TResult read(const UUID &uuid, const ArchiveReadCallback &callback,
            void *userData) override;

        /**
         * \brief 按 UUID 写入列表首项
         * \param [in] uuid : 传给首项 write 的 UUID
         * \param [in] callback : 原样传给首项
         * \param [in] userData : 原样传给首项
         * \return 首项可写时返回其 write 的结果。列表为空、首项为空或未带 kAppend / kTruncate 时断言并返回 T3D_ERR_NOT_WRAITABLE_FILE
         */
        TResult write(const UUID &uuid, const ArchiveWriteCallback &callback,
            void *userData) override;

    protected:
        /**
         * \brief 构造聚合档案
         * \param [in] name : 档案名称
         * \param [in] mode : 访问模式
         */
        CompositeArchive(const String &name, AccessMode mode);

        /**
         * \brief 判断子档案是否带写标志（kAppend 或 kTruncate）
         * \param [in] archive : 子档案；nullptr 返回 false
         * \return 可写返回 true
         */
        static bool isWritable(const Archive *archive);

        /**
         * \brief 搜索链条目：子档案及其优先级
         */
        struct Entry
        {
            ArchivePtr  archive {nullptr};  ///< 子档案
            int32_t     priority {0};       ///< 优先级，数值越小越先搜索
        };

        TArray<Entry>   mEntries {};        ///< 按优先级升序排列的子档案列表
    };
}


#endif  /*__T3D_COMPOSITE_ARCHIVE_H__*/
