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

#include "T3DMetalMSLReflect.h"
#include "T3DMetalError.h"

#include <cctype>
#include <cstdlib>
#include <limits>
#include <unordered_map>
#include <unordered_set>
#include <vector>


namespace Tiny3D
{
    namespace
    {
        enum class TokenKind
        {
            kIdent,
            kNumber,
            kSymbol
        };

        struct Token
        {
            TokenKind kind {TokenKind::kSymbol};
            String    text;
        };

        struct TypeLayout
        {
            uint32_t                        size {0};
            uint32_t                        align {0};
            ShaderConstantParam::DATA_TYPE  scalarType {ShaderConstantParam::DATA_TYPE::DT_FLOAT};
            ShaderConstantParam::DATA_TYPE  arrayType {ShaderConstantParam::DATA_TYPE::DT_FLOAT_ARRAY};
        };

        struct StructMemberDef
        {
            String   typeName;
            String   name;
            uint32_t arrayCount {1};
            bool     isArray {false};
        };

        struct StructDef
        {
            String                      name;
            std::vector<StructMemberDef> members;
            bool                        hasUnsupportedLayout {false};
            String                      unsupportedReason;
        };

        struct EntryFunctionDef
        {
            SHADER_STAGE        stage {SHADER_STAGE::kUnknown};
            String              name;
            std::vector<Token>  paramTokens;
            bool                hasBody {false};
        };

        struct ReflectedConstant
        {
            String                          cbufferName;
            String                          paramName;
            uint32_t                        bindingPoint {0};
            uint32_t                        offset {0};
            uint32_t                        size {0};
            ShaderConstantParam::DATA_TYPE  dataType {ShaderConstantParam::DATA_TYPE::DT_FLOAT};
        };

        struct ReflectedTexture
        {
            String       name;
            uint32_t     bindingPoint {0};
            TEXTURE_TYPE texType {TEXTURE_TYPE::TT_2D};
        };

        struct ReflectedSampler
        {
            String   rawName;
            String   pairedName;
            uint32_t bindingPoint {0};
        };

        struct ParsedMSLBindings
        {
            String                         entryName;
            std::vector<ReflectedConstant> constants;
            std::vector<ReflectedTexture>  textures;
            std::vector<ReflectedSampler>  samplers;
        };

        uint32_t alignUp(uint32_t value, uint32_t alignment)
        {
            if (alignment <= 1)
            {
                return value;
            }
            const uint32_t rem = value % alignment;
            if (rem == 0)
            {
                return value;
            }
            const uint32_t pad = alignment - rem;
            if (value > std::numeric_limits<uint32_t>::max() - pad)
            {
                return std::numeric_limits<uint32_t>::max();
            }
            return value + pad;
        }

        bool isIdentStart(unsigned char ch)
        {
            return std::isalpha(ch) != 0 || ch == '_';
        }

        bool isIdentContinue(unsigned char ch)
        {
            return std::isalnum(ch) != 0 || ch == '_';
        }

        /// 剥离注释与预处理器行，并将源码切分为 token 流
        bool tokenizeMSL(const char *source, size_t length, std::vector<Token> &outTokens, String &outError)
        {
            outTokens.clear();

            size_t i = 0;
            bool atLineStart = true;

            while (i < length)
            {
                const unsigned char ch = static_cast<unsigned char>(source[i]);

                if (ch == '\r' || ch == '\n')
                {
                    atLineStart = true;
                    ++i;
                    continue;
                }

                if (std::isspace(ch) != 0)
                {
                    ++i;
                    continue;
                }

                // 单行注释
                if (ch == '/' && i + 1 < length && source[i + 1] == '/')
                {
                    i += 2;
                    while (i < length && source[i] != '\n')
                    {
                        ++i;
                    }
                    continue;
                }

                // 块注释
                if (ch == '/' && i + 1 < length && source[i + 1] == '*')
                {
                    i += 2;
                    bool closed = false;
                    while (i + 1 < length)
                    {
                        if (source[i] == '*' && source[i + 1] == '/')
                        {
                            i += 2;
                            closed = true;
                            break;
                        }
                        if (source[i] == '\n')
                        {
                            atLineStart = true;
                        }
                        ++i;
                    }
                    if (!closed)
                    {
                        outError = "Unterminated block comment in MSL source";
                        return false;
                    }
                    continue;
                }

                // 预处理行（支持行尾 \ 续行）
                if (atLineStart && ch == '#')
                {
                    while (i < length)
                    {
                        if (source[i] == '\\' && i + 1 < length)
                        {
                            if (source[i + 1] == '\n')
                            {
                                i += 2;
                                continue;
                            }
                            if (source[i + 1] == '\r' && i + 2 < length && source[i + 2] == '\n')
                            {
                                i += 3;
                                continue;
                            }
                        }
                        if (source[i] == '\n')
                        {
                            ++i;
                            break;
                        }
                        ++i;
                    }
                    atLineStart = true;
                    continue;
                }

                atLineStart = false;

                // 字符串字面量
                if (ch == '"' || ch == '\'')
                {
                    const char quote = static_cast<char>(ch);
                    ++i;
                    while (i < length)
                    {
                        if (source[i] == '\\' && i + 1 < length)
                        {
                            i += 2;
                            continue;
                        }
                        if (source[i] == quote)
                        {
                            ++i;
                            break;
                        }
                        ++i;
                    }
                    continue;
                }

                // 标识符（支持 :: 命名空间合并前由解析器处理）
                if (isIdentStart(ch))
                {
                    const size_t start = i;
                    ++i;
                    while (i < length && isIdentContinue(static_cast<unsigned char>(source[i])))
                    {
                        ++i;
                    }
                    outTokens.push_back(Token{TokenKind::kIdent, String(source + start, i - start)});
                    continue;
                }

                // 数字字面量
                if (std::isdigit(ch) != 0)
                {
                    const size_t start = i;
                    ++i;
                    while (i < length && (std::isalnum(static_cast<unsigned char>(source[i])) != 0 || source[i] == '.'))
                    {
                        ++i;
                    }
                    outTokens.push_back(Token{TokenKind::kNumber, String(source + start, i - start)});
                    continue;
                }

                // 双字符符号 ::
                if (ch == ':' && i + 1 < length && source[i + 1] == ':')
                {
                    outTokens.push_back(Token{TokenKind::kSymbol, "::"});
                    i += 2;
                    continue;
                }

                outTokens.push_back(Token{TokenKind::kSymbol, String(1, static_cast<char>(ch))});
                ++i;
            }

            return true;
        }

        bool parseUnsignedInt(const Token &tok, uint32_t &outVal)
        {
            if (tok.kind != TokenKind::kNumber || tok.text.empty())
            {
                return false;
            }
            for (char c : tok.text)
            {
                if (!std::isdigit(static_cast<unsigned char>(c)))
                {
                    return false;
                }
            }
            char *endPtr = nullptr;
            unsigned long val = std::strtoul(tok.text.c_str(), &endPtr, 10);
            if (endPtr == nullptr || *endPtr != '\0' || val > std::numeric_limits<uint32_t>::max())
            {
                return false;
            }
            outVal = static_cast<uint32_t>(val);
            return true;
        }

        String stripMetalNamespace(const String &typeName)
        {
            static const String kPrefix = "metal::";
            if (typeName.compare(0, kPrefix.size(), kPrefix) == 0)
            {
                return typeName.substr(kPrefix.size());
            }
            return typeName;
        }

        bool lookupBuiltinTypeLayout(const String &rawType, TypeLayout &outLayout)
        {
            const String t = stripMetalNamespace(rawType);

            using DT = ShaderConstantParam::DATA_TYPE;

            if (t == "bool")
            {
                outLayout = {1, 1, DT::DT_BOOL, DT::DT_BOOL_ARRAY};
                return true;
            }
            if (t == "float")
            {
                outLayout = {4, 4, DT::DT_FLOAT, DT::DT_FLOAT_ARRAY};
                return true;
            }
            if (t == "int" || t == "uint" || t == "int32_t" || t == "uint32_t")
            {
                outLayout = {4, 4, DT::DT_INTEGER, DT::DT_INTEGER_ARRAY};
                return true;
            }
            if (t == "half")
            {
                outLayout = {2, 2, DT::DT_FLOAT, DT::DT_FLOAT_ARRAY};
                return true;
            }
            if (t == "float2" || t == "packed_float2")
            {
                outLayout = {8, (t[0] == 'p') ? 4u : 8u, DT::DT_FLOAT_ARRAY, DT::DT_FLOAT_ARRAY};
                return true;
            }
            if (t == "float3")
            {
                // MSL 规范：float3 的 sizeof 与 alignof 均为 16 字节
                outLayout = {16, 16, DT::DT_FLOAT_ARRAY, DT::DT_FLOAT_ARRAY};
                return true;
            }
            if (t == "packed_float3")
            {
                outLayout = {12, 4, DT::DT_FLOAT_ARRAY, DT::DT_FLOAT_ARRAY};
                return true;
            }
            if (t == "float4")
            {
                outLayout = {16, 16, DT::DT_VECTOR4, DT::DT_VECTOR4_ARRAY};
                return true;
            }
            if (t == "packed_float4")
            {
                outLayout = {16, 4, DT::DT_VECTOR4, DT::DT_VECTOR4_ARRAY};
                return true;
            }
            if (t == "int2" || t == "uint2" || t == "packed_int2" || t == "packed_uint2")
            {
                outLayout = {8, (t[0] == 'p') ? 4u : 8u, DT::DT_INTEGER_ARRAY, DT::DT_INTEGER_ARRAY};
                return true;
            }
            if (t == "int3" || t == "uint3")
            {
                outLayout = {16, 16, DT::DT_INTEGER_ARRAY, DT::DT_INTEGER_ARRAY};
                return true;
            }
            if (t == "packed_int3" || t == "packed_uint3")
            {
                outLayout = {12, 4, DT::DT_INTEGER_ARRAY, DT::DT_INTEGER_ARRAY};
                return true;
            }
            if (t == "int4" || t == "uint4")
            {
                outLayout = {16, 16, DT::DT_INTEGER_ARRAY, DT::DT_INTEGER_ARRAY};
                return true;
            }
            if (t == "packed_int4" || t == "packed_uint4")
            {
                outLayout = {16, 4, DT::DT_INTEGER_ARRAY, DT::DT_INTEGER_ARRAY};
                return true;
            }
            if (t == "half2")
            {
                outLayout = {4, 4, DT::DT_FLOAT_ARRAY, DT::DT_FLOAT_ARRAY};
                return true;
            }
            if (t == "half3")
            {
                outLayout = {8, 8, DT::DT_FLOAT_ARRAY, DT::DT_FLOAT_ARRAY};
                return true;
            }
            if (t == "half4")
            {
                outLayout = {8, 8, DT::DT_FLOAT_ARRAY, DT::DT_FLOAT_ARRAY};
                return true;
            }
            if (t == "float2x2")
            {
                outLayout = {16, 8, DT::DT_FLOAT_ARRAY, DT::DT_FLOAT_ARRAY};
                return true;
            }
            if (t == "float2x3")
            {
                outLayout = {32, 16, DT::DT_FLOAT_ARRAY, DT::DT_FLOAT_ARRAY};
                return true;
            }
            if (t == "float2x4")
            {
                outLayout = {32, 16, DT::DT_FLOAT_ARRAY, DT::DT_FLOAT_ARRAY};
                return true;
            }
            if (t == "float3x2")
            {
                outLayout = {24, 8, DT::DT_FLOAT_ARRAY, DT::DT_FLOAT_ARRAY};
                return true;
            }
            if (t == "float3x3")
            {
                outLayout = {48, 16, DT::DT_FLOAT_ARRAY, DT::DT_FLOAT_ARRAY};
                return true;
            }
            if (t == "float3x4")
            {
                outLayout = {48, 16, DT::DT_FLOAT_ARRAY, DT::DT_FLOAT_ARRAY};
                return true;
            }
            if (t == "float4x2")
            {
                outLayout = {32, 8, DT::DT_FLOAT_ARRAY, DT::DT_FLOAT_ARRAY};
                return true;
            }
            if (t == "float4x3")
            {
                outLayout = {64, 16, DT::DT_FLOAT_ARRAY, DT::DT_FLOAT_ARRAY};
                return true;
            }
            if (t == "float4x4")
            {
                outLayout = {64, 16, DT::DT_MATRIX4, DT::DT_MATRIX4_ARRAY};
                return true;
            }
            return false;
        }

        bool lookupTextureType(const String &rawType, TEXTURE_TYPE &outType)
        {
            const String t = stripMetalNamespace(rawType);
            if (t == "texture1d")
            {
                outType = TEXTURE_TYPE::TT_1D;
                return true;
            }
            if (t == "texture2d" || t == "texture2d_ms" || t == "depth2d" || t == "depth2d_ms")
            {
                outType = TEXTURE_TYPE::TT_2D;
                return true;
            }
            if (t == "texture2d_array" || t == "texture2d_ms_array" || t == "depth2d_array" || t == "depth2d_ms_array")
            {
                outType = TEXTURE_TYPE::TT_2D_ARRAY;
                return true;
            }
            if (t == "texture3d")
            {
                outType = TEXTURE_TYPE::TT_3D;
                return true;
            }
            if (t == "texturecube" || t == "depthcube")
            {
                outType = TEXTURE_TYPE::TT_CUBE;
                return true;
            }
            if (t == "texturecube_array" || t == "depthcube_array")
            {
                outType = TEXTURE_TYPE::TT_CUBE_ARRAY;
                return true;
            }
            return false;
        }

        /// 跳过 [[ ... ]] 属性块；调用时 tokens[pos] 与 tokens[pos+1] 均为 "["
        bool skipDoubleBracketAttr(const std::vector<Token> &tokens, size_t &pos)
        {
            if (pos + 1 >= tokens.size() || tokens[pos].text != "[" || tokens[pos + 1].text != "[")
            {
                return false;
            }
            pos += 2;
            int parenDepth = 0;
            while (pos + 1 < tokens.size())
            {
                if (tokens[pos].text == "(")
                {
                    ++parenDepth;
                }
                else if (tokens[pos].text == ")")
                {
                    if (parenDepth > 0) --parenDepth;
                }
                else if (parenDepth == 0 && tokens[pos].text == "]" && tokens[pos + 1].text == "]")
                {
                    pos += 2;
                    return true;
                }
                ++pos;
            }
            return false;
        }

        /// 解析顶层 struct 定义体
        void parseStructBody(const std::vector<Token> &tokens, size_t bodyStart, size_t bodyEnd, StructDef &def)
        {
            size_t pos = bodyStart;
            while (pos < bodyEnd)
            {
                // 找到当前成员语句的 ';'（同时留意嵌套大括号）
                size_t stmtStart = pos;
                int braceDepth = 0;
                bool foundNestedBrace = false;
                while (pos < bodyEnd)
                {
                    if (tokens[pos].text == "{")
                    {
                        ++braceDepth;
                        foundNestedBrace = true;
                    }
                    else if (tokens[pos].text == "}")
                    {
                        if (braceDepth > 0) --braceDepth;
                    }
                    else if (braceDepth == 0 && tokens[pos].text == ";")
                    {
                        break;
                    }
                    ++pos;
                }

                const size_t stmtEnd = pos;
                if (pos < bodyEnd && tokens[pos].text == ";")
                {
                    ++pos;
                }

                if (stmtStart == stmtEnd)
                {
                    continue;
                }

                if (foundNestedBrace)
                {
                    def.hasUnsupportedLayout = true;
                    def.unsupportedReason = "Nested anonymous struct/union or method inside struct is unsupported";
                    return;
                }

                // 收集成员 token（剥离 [[...]] 属性）
                std::vector<Token> stmt;
                for (size_t k = stmtStart; k < stmtEnd;)
                {
                    if (k + 1 < stmtEnd && tokens[k].text == "[" && tokens[k + 1].text == "[")
                    {
                        size_t next = k;
                        if (!skipDoubleBracketAttr(tokens, next) || next > stmtEnd)
                        {
                            def.hasUnsupportedLayout = true;
                            def.unsupportedReason = "Malformed attribute inside struct";
                            return;
                        }
                        k = next;
                        continue;
                    }
                    stmt.push_back(tokens[k]);
                    ++k;
                }

                if (stmt.empty())
                {
                    continue;
                }

                // 检查不支持的关键字/符号：alignas / union / struct / * / :（位域）/ 模板
                for (const auto &tok : stmt)
                {
                    if (tok.kind == TokenKind::kIdent &&
                        (tok.text == "alignas" || tok.text == "union" || tok.text == "struct" || tok.text == "typedef" || tok.text == "using"))
                    {
                        def.hasUnsupportedLayout = true;
                        def.unsupportedReason = "Unsupported member qualifier '" + tok.text + "' in struct '" + def.name + "'";
                        return;
                    }
                    if (tok.kind == TokenKind::kSymbol &&
                        (tok.text == "*" || tok.text == "&" || tok.text == ":" || tok.text == "<" || tok.text == ">" || tok.text == "="))
                    {
                        def.hasUnsupportedLayout = true;
                        def.unsupportedReason = "Unsupported member syntax '" + tok.text + "' in struct '" + def.name + "'";
                        return;
                    }
                }

                // 合并可选命名空间前缀的成员类型（如 metal::float4）
                size_t idx = 0;
                if (stmt[idx].kind != TokenKind::kIdent)
                {
                    def.hasUnsupportedLayout = true;
                    def.unsupportedReason = "Expected member type identifier in struct '" + def.name + "'";
                    return;
                }

                String memberType = stmt[idx].text;
                ++idx;
                while (idx + 1 < stmt.size() && stmt[idx].text == "::" && stmt[idx + 1].kind == TokenKind::kIdent)
                {
                    memberType += "::";
                    memberType += stmt[idx + 1].text;
                    idx += 2;
                }

                if (idx >= stmt.size())
                {
                    def.hasUnsupportedLayout = true;
                    def.unsupportedReason = "Missing member name in struct '" + def.name + "'";
                    return;
                }

                // 解析一个或多个逗号分隔的声明器：name 或 name[N]
                while (idx < stmt.size())
                {
                    if (stmt[idx].kind != TokenKind::kIdent)
                    {
                        def.hasUnsupportedLayout = true;
                        def.unsupportedReason = "Expected member name in struct '" + def.name + "'";
                        return;
                    }

                    StructMemberDef member;
                    member.typeName = memberType;
                    member.name = stmt[idx].text;
                    ++idx;

                    if (idx < stmt.size() && stmt[idx].text == "[")
                    {
                        // 仅支持一维正整数常量数组 [N]
                        if (idx + 2 >= stmt.size() || stmt[idx + 2].text != "]")
                        {
                            def.hasUnsupportedLayout = true;
                            def.unsupportedReason = "Unsupported array dimension expression for member '" + member.name + "'";
                            return;
                        }
                        uint32_t count = 0;
                        if (!parseUnsignedInt(stmt[idx + 1], count) || count == 0)
                        {
                            def.hasUnsupportedLayout = true;
                            def.unsupportedReason = "Invalid array length for member '" + member.name + "'";
                            return;
                        }
                        member.isArray = true;
                        member.arrayCount = count;
                        idx += 3;

                        if (idx < stmt.size() && stmt[idx].text == "[")
                        {
                            def.hasUnsupportedLayout = true;
                            def.unsupportedReason = "Multi-dimensional array unsupported for member '" + member.name + "'";
                            return;
                        }
                    }

                    def.members.push_back(member);

                    if (idx < stmt.size())
                    {
                        if (stmt[idx].text == ",")
                        {
                            ++idx;
                            if (idx >= stmt.size())
                            {
                                def.hasUnsupportedLayout = true;
                                def.unsupportedReason = "Trailing comma in struct member declaration";
                                return;
                            }
                        }
                        else
                        {
                            def.hasUnsupportedLayout = true;
                            def.unsupportedReason = "Unexpected token '" + stmt[idx].text + "' in struct '" + def.name + "'";
                            return;
                        }
                    }
                }
            }
        }

        /// 递归计算结构体整体布局（大小与对齐），同时校验所有成员
        bool computeStructLayout(
            const String &structName,
            const std::unordered_map<String, StructDef> &structs,
            std::unordered_set<String> &visiting,
            uint32_t &outSize,
            uint32_t &outAlign,
            String &outError)
        {
            const auto it = structs.find(structName);
            if (it == structs.end())
            {
                outError = "Undefined struct type '" + structName + "'";
                return false;
            }
            const StructDef &def = it->second;
            if (def.hasUnsupportedLayout)
            {
                outError = def.unsupportedReason;
                return false;
            }
            if (def.members.empty())
            {
                outError = "Constant buffer struct '" + structName + "' has no members";
                return false;
            }
            if (!visiting.insert(structName).second)
            {
                outError = "Cyclic struct reference detected for '" + structName + "'";
                return false;
            }

            uint32_t offset = 0;
            uint32_t maxAlign = 1;
            for (const auto &member : def.members)
            {
                uint32_t elemSize = 0;
                uint32_t elemAlign = 0;
                TypeLayout builtin {};
                if (lookupBuiltinTypeLayout(member.typeName, builtin))
                {
                    elemSize = builtin.size;
                    elemAlign = builtin.align;
                }
                else
                {
                    if (!computeStructLayout(stripMetalNamespace(member.typeName), structs, visiting, elemSize, elemAlign, outError))
                    {
                        visiting.erase(structName);
                        return false;
                    }
                }

                const uint32_t elemStride = alignUp(elemSize, elemAlign);
                if (elemStride == 0 || member.arrayCount > std::numeric_limits<uint32_t>::max() / elemStride)
                {
                    outError = "Size overflow for member '" + member.name + "' in struct '" + structName + "'";
                    visiting.erase(structName);
                    return false;
                }
                const uint32_t totalSize = elemStride * member.arrayCount;

                offset = alignUp(offset, elemAlign);
                if (offset > std::numeric_limits<uint32_t>::max() - totalSize)
                {
                    outError = "Offset overflow for member '" + member.name + "' in struct '" + structName + "'";
                    visiting.erase(structName);
                    return false;
                }
                offset += totalSize;
                if (elemAlign > maxAlign)
                {
                    maxAlign = elemAlign;
                }
            }

            visiting.erase(structName);
            outAlign = maxAlign;
            outSize = alignUp(offset, maxAlign);
            return true;
        }

        /// 收集顶层结构体定义与 vertex/fragment 入口函数
        bool collectTopLevelDecls(
            const std::vector<Token> &tokens,
            std::unordered_map<String, StructDef> &outStructs,
            std::vector<EntryFunctionDef> &outEntries,
            String &outError)
        {
            outStructs.clear();
            outEntries.clear();

            int braceDepth = 0;
            size_t pos = 0;

            while (pos < tokens.size())
            {
                if (tokens[pos].text == "{")
                {
                    ++braceDepth;
                    ++pos;
                    continue;
                }
                if (tokens[pos].text == "}")
                {
                    if (braceDepth > 0) --braceDepth;
                    ++pos;
                    continue;
                }

                if (braceDepth != 0)
                {
                    ++pos;
                    continue;
                }

                // 顶层 struct 定义
                if (tokens[pos].kind == TokenKind::kIdent && tokens[pos].text == "struct")
                {
                    if (pos + 2 < tokens.size() && tokens[pos + 1].kind == TokenKind::kIdent && tokens[pos + 2].text == "{")
                    {
                        const String name = tokens[pos + 1].text;
                        const size_t bodyStart = pos + 3;
                        size_t scan = bodyStart;
                        int depth = 1;
                        while (scan < tokens.size() && depth > 0)
                        {
                            if (tokens[scan].text == "{") ++depth;
                            else if (tokens[scan].text == "}") --depth;
                            ++scan;
                        }
                        if (depth != 0)
                        {
                            outError = "Unclosed struct definition '" + name + "'";
                            return false;
                        }
                        const size_t bodyEnd = scan - 1;
                        StructDef def;
                        def.name = name;
                        parseStructBody(tokens, bodyStart, bodyEnd, def);
                        outStructs[name] = std::move(def);
                        pos = scan;
                        continue;
                    }
                }

                // 顶层 vertex / fragment 入口函数
                if (tokens[pos].kind == TokenKind::kIdent &&
                    (tokens[pos].text == "vertex" || tokens[pos].text == "fragment"))
                {
                    const SHADER_STAGE fnStage = (tokens[pos].text == "vertex")
                        ? SHADER_STAGE::kVertex
                        : SHADER_STAGE::kPixel;

                    // 向前查找紧跟 '(' 的函数名标识符（跳过返回类型和 [[...]] 属性）
                    size_t scan = pos + 1;
                    size_t openParenPos = std::string::npos;
                    int angleDepth = 0;
                    while (scan < tokens.size())
                    {
                        if (scan + 1 < tokens.size() && tokens[scan].text == "[" && tokens[scan + 1].text == "[")
                        {
                            if (!skipDoubleBracketAttr(tokens, scan))
                            {
                                outError = "Malformed attribute in function signature";
                                return false;
                            }
                            continue;
                        }
                        if (tokens[scan].text == "<")
                        {
                            ++angleDepth;
                        }
                        else if (tokens[scan].text == ">")
                        {
                            if (angleDepth > 0) --angleDepth;
                        }
                        else if (angleDepth == 0 && tokens[scan].text == "(")
                        {
                            openParenPos = scan;
                            break;
                        }
                        else if (angleDepth == 0 && (tokens[scan].text == ";" || tokens[scan].text == "{"))
                        {
                            break;
                        }
                        ++scan;
                    }

                    if (openParenPos != std::string::npos && openParenPos > pos + 1 &&
                        tokens[openParenPos - 1].kind == TokenKind::kIdent)
                    {
                        const String fnName = tokens[openParenPos - 1].text;
                        // 配对参数列表 ')'
                        size_t p = openParenPos + 1;
                        int parenDepth = 1;
                        while (p < tokens.size() && parenDepth > 0)
                        {
                            if (tokens[p].text == "(") ++parenDepth;
                            else if (tokens[p].text == ")") --parenDepth;
                            ++p;
                        }
                        if (parenDepth != 0)
                        {
                            outError = "Unclosed parameter list for function '" + fnName + "'";
                            return false;
                        }
                        const size_t closeParenPos = p - 1;

                        // 判断其后是否为函数体 '{'（忽略可能的函数级 [[...]]）
                        size_t afterParen = closeParenPos + 1;
                        while (afterParen + 1 < tokens.size() &&
                            tokens[afterParen].text == "[" && tokens[afterParen + 1].text == "[")
                        {
                            if (!skipDoubleBracketAttr(tokens, afterParen))
                            {
                                break;
                            }
                        }

                        EntryFunctionDef entry;
                        entry.stage = fnStage;
                        entry.name = fnName;
                        entry.hasBody = (afterParen < tokens.size() && tokens[afterParen].text == "{");
                        entry.paramTokens.assign(tokens.begin() + openParenPos + 1, tokens.begin() + closeParenPos);
                        outEntries.push_back(std::move(entry));

                        pos = afterParen;
                        continue;
                    }
                }

                ++pos;
            }

            return true;
        }

        const EntryFunctionDef *selectEntryFunction(
            const std::vector<EntryFunctionDef> &entries,
            SHADER_STAGE stage)
        {
            const char *vsPriority[] = { "main0", "main", "vertex_main", "vs_main", nullptr };
            const char *psPriority[] = { "main0", "main", "fragment_main", "ps_main", nullptr };
            const char **candidates = (stage == SHADER_STAGE::kVertex) ? vsPriority : psPriority;

            // 先优先带函数体的定义，再考虑前向声明
            for (int pass = 0; pass < 2; ++pass)
            {
                const bool requireBody = (pass == 0);
                for (int i = 0; candidates[i] != nullptr; ++i)
                {
                    for (const auto &entry : entries)
                    {
                        if (entry.stage == stage && entry.name == candidates[i] && (!requireBody || entry.hasBody))
                        {
                            return &entry;
                        }
                    }
                }
            }
            return nullptr;
        }

        struct ParsedAttr
        {
            String   name;
            bool     hasArg {false};
            uint32_t arg {0};
            bool     argValid {true};
        };

        /// 解析单个函数参数中的 [[...]] 属性和去掉属性后的 token
        bool parseSingleParam(
            const std::vector<Token> &paramTokens,
            std::vector<Token> &outDeclTokens,
            std::vector<ParsedAttr> &outAttrs,
            String &outError)
        {
            outDeclTokens.clear();
            outAttrs.clear();

            for (size_t i = 0; i < paramTokens.size();)
            {
                if (i + 1 < paramTokens.size() && paramTokens[i].text == "[" && paramTokens[i + 1].text == "[")
                {
                    size_t attrStart = i + 2;
                    size_t attrEnd = attrStart;
                    int parenDepth = 0;
                    bool closed = false;
                    while (attrEnd + 1 < paramTokens.size())
                    {
                        if (paramTokens[attrEnd].text == "(") ++parenDepth;
                        else if (paramTokens[attrEnd].text == ")")
                        {
                            if (parenDepth > 0) --parenDepth;
                        }
                        else if (parenDepth == 0 && paramTokens[attrEnd].text == "]" && paramTokens[attrEnd + 1].text == "]")
                        {
                            closed = true;
                            break;
                        }
                        ++attrEnd;
                    }
                    if (!closed)
                    {
                        outError = "Unclosed [[...]] attribute in entry parameter";
                        return false;
                    }

                    if (attrStart < attrEnd && paramTokens[attrStart].kind == TokenKind::kIdent)
                    {
                        ParsedAttr attr;
                        attr.name = paramTokens[attrStart].text;
                        if (attrStart + 1 < attrEnd && paramTokens[attrStart + 1].text == "(")
                        {
                            attr.hasArg = true;
                            if (attrStart + 4 == attrEnd && paramTokens[attrStart + 3].text == ")")
                            {
                                attr.argValid = parseUnsignedInt(paramTokens[attrStart + 2], attr.arg);
                            }
                            else
                            {
                                attr.argValid = false;
                            }
                        }
                        outAttrs.push_back(attr);
                    }
                    i = attrEnd + 2;
                    continue;
                }

                outDeclTokens.push_back(paramTokens[i]);
                ++i;
            }

            return true;
        }

        /// 按顶层逗号分割参数列表
        std::vector<std::vector<Token>> splitParameters(const std::vector<Token> &paramTokens)
        {
            std::vector<std::vector<Token>> result;
            if (paramTokens.empty())
            {
                return result;
            }

            std::vector<Token> current;
            int angleDepth = 0;
            int parenDepth = 0;
            int bracketDepth = 0;

            for (const auto &tok : paramTokens)
            {
                if (tok.text == "<") ++angleDepth;
                else if (tok.text == ">") { if (angleDepth > 0) --angleDepth; }
                else if (tok.text == "(") ++parenDepth;
                else if (tok.text == ")") { if (parenDepth > 0) --parenDepth; }
                else if (tok.text == "[") ++bracketDepth;
                else if (tok.text == "]") { if (bracketDepth > 0) --bracketDepth; }
                else if (tok.text == "," && angleDepth == 0 && parenDepth == 0 && bracketDepth == 0)
                {
                    result.push_back(std::move(current));
                    current.clear();
                    continue;
                }
                current.push_back(tok);
            }
            if (!current.empty())
            {
                result.push_back(std::move(current));
            }
            return result;
        }

        /// 提取声明中的主类型名（剥离模板参数、修饰符、&/*）与变量名
        bool extractTypeAndVarName(
            const std::vector<Token> &declTokens,
            String &outAddressSpace,
            String &outBaseType,
            String &outVarName,
            bool &outIsPointerOrRef,
            String &outError)
        {
            outAddressSpace.clear();
            outBaseType.clear();
            outVarName.clear();
            outIsPointerOrRef = false;

            if (declTokens.empty())
            {
                outError = "Empty parameter declaration";
                return false;
            }

            // 最后一个标识符即为参数变量名
            size_t varIdx = declTokens.size();
            for (size_t i = declTokens.size(); i > 0; --i)
            {
                if (declTokens[i - 1].kind == TokenKind::kIdent)
                {
                    varIdx = i - 1;
                    break;
                }
            }
            if (varIdx == declTokens.size())
            {
                outError = "Parameter declaration missing variable name";
                return false;
            }
            outVarName = declTokens[varIdx].text;

            // 在 [0, varIdx) 中解析地址空间与类型名
            size_t i = 0;
            while (i < varIdx)
            {
                const Token &tok = declTokens[i];
                if (tok.kind == TokenKind::kIdent &&
                    (tok.text == "constant" || tok.text == "device" || tok.text == "thread" || tok.text == "threadgroup"))
                {
                    outAddressSpace = tok.text;
                    ++i;
                    continue;
                }
                if (tok.kind == TokenKind::kIdent && (tok.text == "const" || tok.text == "struct"))
                {
                    ++i;
                    continue;
                }
                if (tok.text == "&" || tok.text == "*")
                {
                    outIsPointerOrRef = true;
                    ++i;
                    continue;
                }
                if (tok.kind == TokenKind::kIdent && outBaseType.empty())
                {
                    outBaseType = tok.text;
                    ++i;
                    while (i + 1 < varIdx && declTokens[i].text == "::" && declTokens[i + 1].kind == TokenKind::kIdent)
                    {
                        outBaseType += "::";
                        outBaseType += declTokens[i + 1].text;
                        i += 2;
                    }
                    // 跳过模板参数 <...>
                    if (i < varIdx && declTokens[i].text == "<")
                    {
                        int depth = 1;
                        ++i;
                        while (i < varIdx && depth > 0)
                        {
                            if (declTokens[i].text == "<") ++depth;
                            else if (declTokens[i].text == ">") --depth;
                            ++i;
                        }
                    }
                    continue;
                }
                ++i;
            }

            if (outBaseType.empty())
            {
                outError = "Parameter '" + outVarName + "' missing type name";
                return false;
            }
            return true;
        }

        TResult parseMSLBindings(
            const char *source,
            size_t length,
            SHADER_STAGE stage,
            ParsedMSLBindings &outResult)
        {
            if (stage == SHADER_STAGE::kHull || stage == SHADER_STAGE::kDomain || stage == SHADER_STAGE::kGeometry)
            {
                T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                    "MSL reflection does not support shader stage %u (HS/DS/GS unsupported) !",
                    static_cast<uint32_t>(stage));
                return T3D_ERR_NOT_IMPLEMENT;
            }

            if (stage != SHADER_STAGE::kVertex && stage != SHADER_STAGE::kPixel)
            {
                T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                    "MSL reflection stage %u is not supported in basic graphics pipeline !",
                    static_cast<uint32_t>(stage));
                return T3D_ERR_METAL_SHADER;
            }

            if (source == nullptr || length == 0)
            {
                T3D_LOG_ERROR(LOG_TAG_METALRENDERER, "MSL reflection failed: shader source is empty !");
                return T3D_ERR_METAL_SHADER;
            }

            std::vector<Token> tokens;
            String errorMsg;
            if (!tokenizeMSL(source, length, tokens, errorMsg))
            {
                T3D_LOG_ERROR(LOG_TAG_METALRENDERER, "MSL reflection tokenize failed: %s", errorMsg.c_str());
                return T3D_ERR_METAL_SHADER;
            }

            std::unordered_map<String, StructDef> structs;
            std::vector<EntryFunctionDef> entries;
            if (!collectTopLevelDecls(tokens, structs, entries, errorMsg))
            {
                T3D_LOG_ERROR(LOG_TAG_METALRENDERER, "MSL reflection parse failed: %s", errorMsg.c_str());
                return T3D_ERR_METAL_SHADER;
            }

            const EntryFunctionDef *entry = selectEntryFunction(entries, stage);
            if (entry == nullptr)
            {
                T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                    "MSL reflection failed: no matching entry function found for stage %u !",
                    static_cast<uint32_t>(stage));
                return T3D_ERR_METAL_SHADER;
            }

            ParsedMSLBindings parsed;
            parsed.entryName = entry->name;

            std::unordered_set<uint32_t> usedBufferSlots;
            std::unordered_set<uint32_t> usedTextureSlots;
            std::unordered_set<uint32_t> usedSamplerSlots;
            std::unordered_set<String> usedConstantNames;
            std::unordered_set<String> usedTextureNames;
            std::unordered_set<String> usedSamplerNames;

            const auto params = splitParameters(entry->paramTokens);
            for (const auto &paramTokens : params)
            {
                if (paramTokens.empty())
                {
                    continue;
                }
                if (paramTokens.size() == 1 && paramTokens[0].text == "void")
                {
                    continue;
                }

                std::vector<Token> declTokens;
                std::vector<ParsedAttr> attrs;
                if (!parseSingleParam(paramTokens, declTokens, attrs, errorMsg))
                {
                    T3D_LOG_ERROR(LOG_TAG_METALRENDERER, "MSL reflection failed in entry '%s': %s",
                        entry->name.c_str(), errorMsg.c_str());
                    return T3D_ERR_METAL_SHADER;
                }

                const ParsedAttr *bufferAttr = nullptr;
                const ParsedAttr *textureAttr = nullptr;
                const ParsedAttr *samplerAttr = nullptr;
                for (const auto &a : attrs)
                {
                    if (a.name == "buffer") bufferAttr = &a;
                    else if (a.name == "texture") textureAttr = &a;
                    else if (a.name == "sampler") samplerAttr = &a;
                }

                if (bufferAttr == nullptr && textureAttr == nullptr && samplerAttr == nullptr)
                {
                    // stage_in / vertex_id / instance_id 等非资源绑定参数
                    continue;
                }

                String addressSpace;
                String baseType;
                String varName;
                bool isPtrOrRef = false;
                if (!extractTypeAndVarName(declTokens, addressSpace, baseType, varName, isPtrOrRef, errorMsg))
                {
                    T3D_LOG_ERROR(LOG_TAG_METALRENDERER, "MSL reflection failed in entry '%s': %s",
                        entry->name.c_str(), errorMsg.c_str());
                    return T3D_ERR_METAL_SHADER;
                }

                if (bufferAttr != nullptr)
                {
                    if (!bufferAttr->hasArg || !bufferAttr->argValid)
                    {
                        T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                            "MSL reflection failed in entry '%s': invalid [[buffer(...)]] slot on '%s' !",
                            entry->name.c_str(), varName.c_str());
                        return T3D_ERR_METAL_SHADER;
                    }

                    const uint32_t slot = bufferAttr->arg;
                    if (slot >= kMetalMaxConstantBufferSlots)
                    {
                        T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                            "MSL reflection failed in entry '%s': buffer slot %u on '%s' exceeds CB limit %u (23..30 reserved for VB) !",
                            entry->name.c_str(), slot, varName.c_str(), kMetalMaxConstantBufferSlots);
                        return T3D_ERR_METAL_SHADER;
                    }
                    if (!usedBufferSlots.insert(slot).second)
                    {
                        T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                            "MSL reflection failed in entry '%s': duplicate [[buffer(%u)]] binding !",
                            entry->name.c_str(), slot);
                        return T3D_ERR_METAL_SHADER;
                    }
                    if (addressSpace != "constant")
                    {
                        T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                            "MSL reflection failed in entry '%s': unsupported buffer address space '%s' on '%s' (expected 'constant') !",
                            entry->name.c_str(), addressSpace.c_str(), varName.c_str());
                        return T3D_ERR_METAL_SHADER;
                    }

                    const String structKey = stripMetalNamespace(baseType);
                    const auto sIt = structs.find(structKey);
                    if (sIt == structs.end())
                    {
                        T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                            "MSL reflection failed in entry '%s': constant buffer struct '%s' not found !",
                            entry->name.c_str(), structKey.c_str());
                        return T3D_ERR_METAL_SHADER;
                    }

                    // 整体布局先做合法性检查
                    std::unordered_set<String> visiting;
                    uint32_t structSize = 0;
                    uint32_t structAlign = 0;
                    if (!computeStructLayout(structKey, structs, visiting, structSize, structAlign, errorMsg))
                    {
                        T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                            "MSL reflection failed in entry '%s': unsupported layout in struct '%s': %s",
                            entry->name.c_str(), structKey.c_str(), errorMsg.c_str());
                        return T3D_ERR_METAL_SHADER;
                    }

                    static const String kTypePrefix = "type_";
                    const bool hasTypePrefix = (structKey.compare(0, kTypePrefix.size(), kTypePrefix) == 0);
                    const String cbName = hasTypePrefix ? structKey.substr(kTypePrefix.size()) : structKey;

                    const StructDef &def = sIt->second;
                    uint32_t curOffset = 0;
                    for (const auto &member : def.members)
                    {
                        uint32_t elemSize = 0;
                        uint32_t elemAlign = 0;
                        ShaderConstantParam::DATA_TYPE dataType = ShaderConstantParam::DATA_TYPE::DT_STRUCT;

                        TypeLayout builtin {};
                        if (lookupBuiltinTypeLayout(member.typeName, builtin))
                        {
                            elemSize = builtin.size;
                            elemAlign = builtin.align;
                            dataType = member.isArray ? builtin.arrayType : builtin.scalarType;
                        }
                        else
                        {
                            visiting.clear();
                            if (!computeStructLayout(stripMetalNamespace(member.typeName), structs, visiting, elemSize, elemAlign, errorMsg))
                            {
                                T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                                    "MSL reflection failed in entry '%s': member '%s' layout error: %s",
                                    entry->name.c_str(), member.name.c_str(), errorMsg.c_str());
                                return T3D_ERR_METAL_SHADER;
                            }
                            dataType = ShaderConstantParam::DATA_TYPE::DT_STRUCT;
                        }

                        const uint32_t elemStride = alignUp(elemSize, elemAlign);
                        const uint32_t memberSize = elemStride * member.arrayCount;
                        curOffset = alignUp(curOffset, elemAlign);

                        String paramName = member.name;
                        const String memberPrefix = cbName + "_";
                        if (hasTypePrefix && paramName.size() > memberPrefix.size() &&
                            paramName.compare(0, memberPrefix.size(), memberPrefix) == 0)
                        {
                            paramName = paramName.substr(memberPrefix.size());
                        }

                        if (!usedConstantNames.insert(paramName).second)
                        {
                            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                                "MSL reflection failed in entry '%s': duplicate constant parameter name '%s' !",
                                entry->name.c_str(), paramName.c_str());
                            return T3D_ERR_METAL_SHADER;
                        }

                        ReflectedConstant rc;
                        rc.cbufferName = cbName;
                        rc.paramName = paramName;
                        rc.bindingPoint = slot;
                        rc.offset = curOffset;
                        rc.size = memberSize;
                        rc.dataType = dataType;
                        parsed.constants.push_back(std::move(rc));

                        curOffset += memberSize;
                    }
                }
                else if (textureAttr != nullptr)
                {
                    if (!textureAttr->hasArg || !textureAttr->argValid)
                    {
                        T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                            "MSL reflection failed in entry '%s': invalid [[texture(...)]] slot on '%s' !",
                            entry->name.c_str(), varName.c_str());
                        return T3D_ERR_METAL_SHADER;
                    }

                    const uint32_t slot = textureAttr->arg;
                    if (slot >= kMetalMaxTextureSlots)
                    {
                        T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                            "MSL reflection failed in entry '%s': texture slot %u on '%s' exceeds limit %u !",
                            entry->name.c_str(), slot, varName.c_str(), kMetalMaxTextureSlots);
                        return T3D_ERR_METAL_SHADER;
                    }
                    if (!usedTextureSlots.insert(slot).second)
                    {
                        T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                            "MSL reflection failed in entry '%s': duplicate [[texture(%u)]] binding !",
                            entry->name.c_str(), slot);
                        return T3D_ERR_METAL_SHADER;
                    }

                    TEXTURE_TYPE texType = TEXTURE_TYPE::TT_2D;
                    if (!lookupTextureType(baseType, texType))
                    {
                        T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                            "MSL reflection failed in entry '%s': unsupported texture type '%s' on '%s' !",
                            entry->name.c_str(), baseType.c_str(), varName.c_str());
                        return T3D_ERR_METAL_SHADER;
                    }
                    if (!usedTextureNames.insert(varName).second)
                    {
                        T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                            "MSL reflection failed in entry '%s': duplicate texture parameter name '%s' !",
                            entry->name.c_str(), varName.c_str());
                        return T3D_ERR_METAL_SHADER;
                    }

                    parsed.textures.push_back(ReflectedTexture{varName, slot, texType});
                }
                else if (samplerAttr != nullptr)
                {
                    if (!samplerAttr->hasArg || !samplerAttr->argValid)
                    {
                        T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                            "MSL reflection failed in entry '%s': invalid [[sampler(...)]] slot on '%s' !",
                            entry->name.c_str(), varName.c_str());
                        return T3D_ERR_METAL_SHADER;
                    }

                    const uint32_t slot = samplerAttr->arg;
                    if (slot >= kMetalMaxSamplerSlots)
                    {
                        T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                            "MSL reflection failed in entry '%s': sampler slot %u on '%s' exceeds limit %u !",
                            entry->name.c_str(), slot, varName.c_str(), kMetalMaxSamplerSlots);
                        return T3D_ERR_METAL_SHADER;
                    }
                    if (!usedSamplerSlots.insert(slot).second)
                    {
                        T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                            "MSL reflection failed in entry '%s': duplicate [[sampler(%u)]] binding !",
                            entry->name.c_str(), slot);
                        return T3D_ERR_METAL_SHADER;
                    }
                    if (stripMetalNamespace(baseType) != "sampler")
                    {
                        T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                            "MSL reflection failed in entry '%s': expected 'sampler' type on '%s', got '%s' !",
                            entry->name.c_str(), varName.c_str(), baseType.c_str());
                        return T3D_ERR_METAL_SHADER;
                    }

                    static const String kSamplerPrefix = "sampler";
                    String pairedName = varName;
                    if (varName.size() > kSamplerPrefix.size() &&
                        varName.compare(0, kSamplerPrefix.size(), kSamplerPrefix) == 0)
                    {
                        pairedName = varName.substr(kSamplerPrefix.size());
                    }

                    if (!usedSamplerNames.insert(pairedName).second)
                    {
                        T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                            "MSL reflection failed in entry '%s': duplicate sampler binding for '%s' !",
                            entry->name.c_str(), pairedName.c_str());
                        return T3D_ERR_METAL_SHADER;
                    }

                    parsed.samplers.push_back(ReflectedSampler{varName, pairedName, slot});
                }
            }

            outResult = std::move(parsed);
            return T3D_OK;
        }
    }

    //--------------------------------------------------------------------------

    TResult reflectMetalMSLAllBindings(
        const char *source,
        size_t length,
        SHADER_STAGE stage,
        ShaderConstantParams &constantParams,
        ShaderSamplerParams &samplerParams,
        String *outEntryName)
    {
        ParsedMSLBindings parsed;
        const TResult ret = parseMSLBindings(source, length, stage, parsed);
        if (T3D_FAILED(ret))
        {
            return ret;
        }

        // 先构建完整临时表，确保不会提交半张表
        ShaderConstantParams tmpConstants;
        for (const auto &rc : parsed.constants)
        {
            ShaderConstantParamPtr param = ShaderConstantParam::create(
                rc.cbufferName, rc.paramName, rc.bindingPoint, rc.size, rc.offset, rc.dataType);
            if (param == nullptr)
            {
                T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                    "MSL reflection failed: unable to allocate ShaderConstantParam '%s' !",
                    rc.paramName.c_str());
                return T3D_ERR_METAL_SHADER;
            }
            tmpConstants.emplace(param->getName(), param);
        }

        ShaderSamplerParams tmpSamplers;
        for (const auto &tex : parsed.textures)
        {
            ShaderSamplerParamPtr param = ShaderSamplerParam::create(tex.name);
            if (param == nullptr)
            {
                return T3D_ERR_METAL_SHADER;
            }
            param->clearUsage();
            param->setTexBinding(tex.bindingPoint);
            param->setTextureType(tex.texType);
            param->setHasTexture(true);
            tmpSamplers.emplace(tex.name, param);
        }

        for (const auto &samp : parsed.samplers)
        {
            ShaderSamplerParamPtr param;
            auto it = tmpSamplers.find(samp.pairedName);
            if (it == tmpSamplers.end())
            {
                param = ShaderSamplerParam::create(samp.pairedName);
                if (param == nullptr)
                {
                    return T3D_ERR_METAL_SHADER;
                }
                param->clearUsage();
                tmpSamplers.emplace(samp.pairedName, param);
            }
            else
            {
                param = it->second;
            }
            param->setSamplerBinding(samp.bindingPoint);
            param->setHasSampler(true);
        }

        constantParams = std::move(tmpConstants);
        samplerParams = std::move(tmpSamplers);
        if (outEntryName != nullptr)
        {
            *outEntryName = parsed.entryName;
        }
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult reflectMetalMSLSamplerBindings(
        const char *source,
        size_t length,
        SHADER_STAGE stage,
        ShaderSamplerParams &samplerParams,
        String *outEntryName)
    {
        ParsedMSLBindings parsed;
        const TResult ret = parseMSLBindings(source, length, stage, parsed);
        if (T3D_FAILED(ret))
        {
            return ret;
        }

        for (auto &item : samplerParams)
        {
            if (item.second != nullptr)
            {
                item.second->clearUsage();
            }
        }

        for (const auto &tex : parsed.textures)
        {
            auto it = samplerParams.find(tex.name);
            if (it != samplerParams.end() && it->second != nullptr)
            {
                it->second->setTexBinding(tex.bindingPoint);
                it->second->setTextureType(tex.texType);
                it->second->setHasTexture(true);
            }
        }

        for (const auto &samp : parsed.samplers)
        {
            auto it = samplerParams.find(samp.pairedName);
            if (it != samplerParams.end() && it->second != nullptr)
            {
                it->second->setSamplerBinding(samp.bindingPoint);
                it->second->setHasSampler(true);
            }
        }

        if (outEntryName != nullptr)
        {
            *outEntryName = parsed.entryName;
        }
        return T3D_OK;
    }
}
