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
        static constexpr uint32_t kMaxStructRecursionDepth = 32;
        static constexpr uint32_t kMaxArrayDimensions      = 4;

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
            uint32_t  line {1};
            uint32_t  col  {1};
        };

        struct TypeLayout
        {
            uint32_t                       size {0};
            uint32_t                       align {0};
            ShaderConstantParam::DATA_TYPE scalarType {ShaderConstantParam::DATA_TYPE::DT_FLOAT};
            ShaderConstantParam::DATA_TYPE arrayType {ShaderConstantParam::DATA_TYPE::DT_FLOAT_ARRAY};
        };

        struct StructMemberDef
        {
            String                typeName;
            String                name;
            std::vector<uint32_t> arrayDims;
            uint32_t              line {1};
            uint32_t              col  {1};
        };

        struct StructDef
        {
            String                       name;
            uint32_t                     line {1};
            uint32_t                     col  {1};
            std::vector<StructMemberDef> members;
            bool                         hasUnsupportedLayout {false};
            String                       unsupportedReason;
            uint32_t                     errorLine {1};
            uint32_t                     errorCol  {1};
        };

        struct EntryFunctionDef
        {
            SHADER_STAGE       stage {SHADER_STAGE::kUnknown};
            String             name;
            uint32_t           line {1};
            uint32_t           col  {1};
            std::vector<Token> paramTokens;
            std::vector<Token> bodyTokens;
            bool               hasBody {false};
        };

        struct ReflectedConstant
        {
            String                         cbufferName;
            String                         paramName;
            uint32_t                       bindingPoint {0};
            uint32_t                       offset {0};
            uint32_t                       size {0};
            ShaderConstantParam::DATA_TYPE dataType {ShaderConstantParam::DATA_TYPE::DT_FLOAT};
        };

        struct ParsedMSLResult
        {
            MetalMSLReflectionDetail       detail;
            std::vector<ReflectedConstant> constants;
        };

        struct ParseError
        {
            String   name;
            uint32_t line {1};
            uint32_t col  {1};
            String   message;
        };

        const char *stageToString(SHADER_STAGE stage)
        {
            switch (stage)
            {
            case SHADER_STAGE::kVertex:   return "Vertex";
            case SHADER_STAGE::kPixel:    return "Pixel";
            case SHADER_STAGE::kCompute:  return "Compute";
            case SHADER_STAGE::kGeometry: return "Geometry";
            case SHADER_STAGE::kHull:     return "Hull";
            case SHADER_STAGE::kDomain:   return "Domain";
            default:                      return "Unknown";
            }
        }

        void logReflectError(SHADER_STAGE stage, const String &name, uint32_t line, uint32_t col, const String &msg)
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "MSL reflection error [stage=%s, name='%s', pos=%u:%u]: %s",
                stageToString(stage),
                name.empty() ? "<none>" : name.c_str(),
                line, col, msg.c_str());
        }

        bool checkedAlignUp(uint32_t value, uint32_t alignment, uint32_t &outValue)
        {
            if (alignment <= 1)
            {
                outValue = value;
                return true;
            }
            const uint32_t rem = value % alignment;
            if (rem == 0)
            {
                outValue = value;
                return true;
            }
            const uint32_t pad = alignment - rem;
            if (value > std::numeric_limits<uint32_t>::max() - pad)
            {
                return false;
            }
            outValue = value + pad;
            return true;
        }

        bool isIdentStart(unsigned char ch)
        {
            return std::isalpha(ch) != 0 || ch == '_';
        }

        bool isIdentContinue(unsigned char ch)
        {
            return std::isalnum(ch) != 0 || ch == '_';
        }

        /// 严格按字节长度验证 UTF-8，且拒绝内嵌 NUL
        bool validateUtf8(const char *source, size_t length, uint32_t &outErrLine, uint32_t &outErrCol)
        {
            uint32_t line = 1;
            uint32_t col = 1;
            size_t i = 0;

            while (i < length)
            {
                const unsigned char c = static_cast<unsigned char>(source[i]);
                if (c == 0)
                {
                    outErrLine = line;
                    outErrCol = col;
                    return false;
                }
                if (c < 0x80)
                {
                    if (c == '\n')
                    {
                        ++line;
                        col = 1;
                    }
                    else
                    {
                        ++col;
                    }
                    ++i;
                    continue;
                }

                size_t extra = 0;
                uint32_t codePoint = 0;
                uint32_t minCodePoint = 0;
                if ((c & 0xE0) == 0xC0)
                {
                    extra = 1;
                    codePoint = c & 0x1F;
                    minCodePoint = 0x80;
                }
                else if ((c & 0xF0) == 0xE0)
                {
                    extra = 2;
                    codePoint = c & 0x0F;
                    minCodePoint = 0x800;
                }
                else if ((c & 0xF8) == 0xF0)
                {
                    extra = 3;
                    codePoint = c & 0x07;
                    minCodePoint = 0x10000;
                }
                else
                {
                    outErrLine = line;
                    outErrCol = col;
                    return false;
                }

                if (i + extra >= length)
                {
                    outErrLine = line;
                    outErrCol = col;
                    return false;
                }

                for (size_t k = 1; k <= extra; ++k)
                {
                    const unsigned char cc = static_cast<unsigned char>(source[i + k]);
                    if ((cc & 0xC0) != 0x80)
                    {
                        outErrLine = line;
                        outErrCol = col;
                        return false;
                    }
                    codePoint = (codePoint << 6) | (cc & 0x3F);
                }

                if (codePoint < minCodePoint || codePoint > 0x10FFFF || (codePoint >= 0xD800 && codePoint <= 0xDFFF))
                {
                    outErrLine = line;
                    outErrCol = col;
                    return false;
                }

                i += extra + 1;
                ++col;
            }

            return true;
        }

        /// 剥离注释与预处理器行，并将源码切分为带行/列坐标的 token 流
        bool tokenizeMSL(const char *source, size_t length, std::vector<Token> &outTokens, ParseError &outError)
        {
            outTokens.clear();

            size_t i = 0;
            uint32_t line = 1;
            uint32_t col = 1;
            bool atLineStart = true;

            auto advance = [&](size_t count)
            {
                for (size_t k = 0; k < count && i < length; ++k)
                {
                    if (source[i] == '\n')
                    {
                        ++line;
                        col = 1;
                    }
                    else
                    {
                        ++col;
                    }
                    ++i;
                }
            };

            while (i < length)
            {
                const unsigned char ch = static_cast<unsigned char>(source[i]);

                if (ch == '\r' || ch == '\n')
                {
                    atLineStart = true;
                    advance(1);
                    continue;
                }

                if (std::isspace(ch) != 0)
                {
                    advance(1);
                    continue;
                }

                // 单行注释
                if (ch == '/' && i + 1 < length && source[i + 1] == '/')
                {
                    advance(2);
                    while (i < length && source[i] != '\n')
                    {
                        advance(1);
                    }
                    continue;
                }

                // 块注释
                if (ch == '/' && i + 1 < length && source[i + 1] == '*')
                {
                    const uint32_t startLine = line;
                    const uint32_t startCol = col;
                    advance(2);
                    bool closed = false;
                    while (i + 1 < length)
                    {
                        if (source[i] == '*' && source[i + 1] == '/')
                        {
                            advance(2);
                            closed = true;
                            break;
                        }
                        if (source[i] == '\n')
                        {
                            atLineStart = true;
                        }
                        advance(1);
                    }
                    if (!closed)
                    {
                        outError = {"<lexer>", startLine, startCol, "Unterminated block comment in MSL source"};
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
                                advance(2);
                                continue;
                            }
                            if (source[i + 1] == '\r' && i + 2 < length && source[i + 2] == '\n')
                            {
                                advance(3);
                                continue;
                            }
                        }
                        if (source[i] == '\n')
                        {
                            advance(1);
                            break;
                        }
                        advance(1);
                    }
                    atLineStart = true;
                    continue;
                }

                atLineStart = false;

                // 字符串/字符字面量
                if (ch == '"' || ch == '\'')
                {
                    const uint32_t startLine = line;
                    const uint32_t startCol = col;
                    const char quote = static_cast<char>(ch);
                    advance(1);
                    bool closed = false;
                    while (i < length)
                    {
                        if (source[i] == '\\' && i + 1 < length)
                        {
                            advance(2);
                            continue;
                        }
                        if (source[i] == quote)
                        {
                            advance(1);
                            closed = true;
                            break;
                        }
                        if (source[i] == '\n')
                        {
                            break;
                        }
                        advance(1);
                    }
                    if (!closed)
                    {
                        outError = {"<lexer>", startLine, startCol, "Unterminated string/char literal in MSL source"};
                        return false;
                    }
                    continue;
                }

                // 标识符
                if (isIdentStart(ch))
                {
                    const size_t start = i;
                    const uint32_t startLine = line;
                    const uint32_t startCol = col;
                    advance(1);
                    while (i < length && isIdentContinue(static_cast<unsigned char>(source[i])))
                    {
                        advance(1);
                    }
                    outTokens.push_back(Token{TokenKind::kIdent, String(source + start, i - start), startLine, startCol});
                    continue;
                }

                // 数字字面量
                if (std::isdigit(ch) != 0)
                {
                    const size_t start = i;
                    const uint32_t startLine = line;
                    const uint32_t startCol = col;
                    advance(1);
                    while (i < length && (std::isalnum(static_cast<unsigned char>(source[i])) != 0 || source[i] == '.'))
                    {
                        advance(1);
                    }
                    outTokens.push_back(Token{TokenKind::kNumber, String(source + start, i - start), startLine, startCol});
                    continue;
                }

                // 双字符符号 ::
                if (ch == ':' && i + 1 < length && source[i + 1] == ':')
                {
                    const uint32_t startLine = line;
                    const uint32_t startCol = col;
                    outTokens.push_back(Token{TokenKind::kSymbol, "::", startLine, startCol});
                    advance(2);
                    continue;
                }

                const uint32_t startLine = line;
                const uint32_t startCol = col;
                outTokens.push_back(Token{TokenKind::kSymbol, String(1, static_cast<char>(ch)), startLine, startCol});
                advance(1);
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

        /// Metal 标准标量、向量、packed 向量与矩阵大小/对齐表（按 Metal Shading Language 规范）
        bool lookupBuiltinTypeLayout(const String &rawType, TypeLayout &outLayout)
        {
            const String t = stripMetalNamespace(rawType);

            using DT = ShaderConstantParam::DATA_TYPE;

            // 1 字节标量与向量（含显式填充常用的 char / uchar / int8_t / uint8_t）
            if (t == "bool")
            {
                outLayout = {1, 1, DT::DT_BOOL, DT::DT_BOOL_ARRAY};
                return true;
            }
            if (t == "bool2")
            {
                outLayout = {2, 2, DT::DT_BOOL_ARRAY, DT::DT_BOOL_ARRAY};
                return true;
            }
            if (t == "bool3" || t == "bool4")
            {
                outLayout = {4, 4, DT::DT_BOOL_ARRAY, DT::DT_BOOL_ARRAY};
                return true;
            }
            if (t == "char" || t == "uchar" || t == "int8_t" || t == "uint8_t")
            {
                outLayout = {1, 1, DT::DT_INTEGER, DT::DT_INTEGER_ARRAY};
                return true;
            }
            if (t == "char2" || t == "uchar2")
            {
                outLayout = {2, 2, DT::DT_INTEGER_ARRAY, DT::DT_INTEGER_ARRAY};
                return true;
            }
            if (t == "packed_char2" || t == "packed_uchar2")
            {
                outLayout = {2, 1, DT::DT_INTEGER_ARRAY, DT::DT_INTEGER_ARRAY};
                return true;
            }
            if (t == "char3" || t == "uchar3" || t == "char4" || t == "uchar4")
            {
                outLayout = {4, 4, DT::DT_INTEGER_ARRAY, DT::DT_INTEGER_ARRAY};
                return true;
            }
            if (t == "packed_char3" || t == "packed_uchar3")
            {
                outLayout = {3, 1, DT::DT_INTEGER_ARRAY, DT::DT_INTEGER_ARRAY};
                return true;
            }
            if (t == "packed_char4" || t == "packed_uchar4")
            {
                outLayout = {4, 1, DT::DT_INTEGER_ARRAY, DT::DT_INTEGER_ARRAY};
                return true;
            }

            // 2 字节标量与向量（short / ushort / half）
            if (t == "short" || t == "ushort" || t == "int16_t" || t == "uint16_t")
            {
                outLayout = {2, 2, DT::DT_INTEGER, DT::DT_INTEGER_ARRAY};
                return true;
            }
            if (t == "short2" || t == "ushort2")
            {
                outLayout = {4, 4, DT::DT_INTEGER_ARRAY, DT::DT_INTEGER_ARRAY};
                return true;
            }
            if (t == "packed_short2" || t == "packed_ushort2")
            {
                outLayout = {4, 2, DT::DT_INTEGER_ARRAY, DT::DT_INTEGER_ARRAY};
                return true;
            }
            if (t == "short3" || t == "ushort3" || t == "short4" || t == "ushort4")
            {
                outLayout = {8, 8, DT::DT_INTEGER_ARRAY, DT::DT_INTEGER_ARRAY};
                return true;
            }
            if (t == "packed_short3" || t == "packed_ushort3")
            {
                outLayout = {6, 2, DT::DT_INTEGER_ARRAY, DT::DT_INTEGER_ARRAY};
                return true;
            }
            if (t == "packed_short4" || t == "packed_ushort4")
            {
                outLayout = {8, 2, DT::DT_INTEGER_ARRAY, DT::DT_INTEGER_ARRAY};
                return true;
            }
            if (t == "half")
            {
                outLayout = {2, 2, DT::DT_FLOAT, DT::DT_FLOAT_ARRAY};
                return true;
            }
            if (t == "half2")
            {
                outLayout = {4, 4, DT::DT_FLOAT_ARRAY, DT::DT_FLOAT_ARRAY};
                return true;
            }
            if (t == "packed_half2")
            {
                outLayout = {4, 2, DT::DT_FLOAT_ARRAY, DT::DT_FLOAT_ARRAY};
                return true;
            }
            if (t == "half3" || t == "half4")
            {
                outLayout = {8, 8, DT::DT_FLOAT_ARRAY, DT::DT_FLOAT_ARRAY};
                return true;
            }
            if (t == "packed_half3")
            {
                outLayout = {6, 2, DT::DT_FLOAT_ARRAY, DT::DT_FLOAT_ARRAY};
                return true;
            }
            if (t == "packed_half4")
            {
                outLayout = {8, 2, DT::DT_FLOAT_ARRAY, DT::DT_FLOAT_ARRAY};
                return true;
            }

            // 4 字节标量与向量（float / int / uint）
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

            // 矩阵类型（MSL 中 floatMxN 为 M 列 floatN）
            if (t == "float2x2") { outLayout = {16, 8,  DT::DT_FLOAT_ARRAY, DT::DT_FLOAT_ARRAY}; return true; }
            if (t == "float2x3") { outLayout = {32, 16, DT::DT_FLOAT_ARRAY, DT::DT_FLOAT_ARRAY}; return true; }
            if (t == "float2x4") { outLayout = {32, 16, DT::DT_FLOAT_ARRAY, DT::DT_FLOAT_ARRAY}; return true; }
            if (t == "float3x2") { outLayout = {24, 8,  DT::DT_FLOAT_ARRAY, DT::DT_FLOAT_ARRAY}; return true; }
            if (t == "float3x3") { outLayout = {48, 16, DT::DT_FLOAT_ARRAY, DT::DT_FLOAT_ARRAY}; return true; }
            if (t == "float3x4") { outLayout = {48, 16, DT::DT_FLOAT_ARRAY, DT::DT_FLOAT_ARRAY}; return true; }
            if (t == "float4x2") { outLayout = {32, 8,  DT::DT_FLOAT_ARRAY, DT::DT_FLOAT_ARRAY}; return true; }
            if (t == "float4x3") { outLayout = {64, 16, DT::DT_FLOAT_ARRAY, DT::DT_FLOAT_ARRAY}; return true; }
            if (t == "float4x4") { outLayout = {64, 16, DT::DT_MATRIX4,     DT::DT_MATRIX4_ARRAY}; return true; }

            if (t == "half2x2")  { outLayout = {8,  4,  DT::DT_FLOAT_ARRAY, DT::DT_FLOAT_ARRAY}; return true; }
            if (t == "half2x3")  { outLayout = {16, 8,  DT::DT_FLOAT_ARRAY, DT::DT_FLOAT_ARRAY}; return true; }
            if (t == "half2x4")  { outLayout = {16, 8,  DT::DT_FLOAT_ARRAY, DT::DT_FLOAT_ARRAY}; return true; }
            if (t == "half3x2")  { outLayout = {12, 4,  DT::DT_FLOAT_ARRAY, DT::DT_FLOAT_ARRAY}; return true; }
            if (t == "half3x3")  { outLayout = {24, 8,  DT::DT_FLOAT_ARRAY, DT::DT_FLOAT_ARRAY}; return true; }
            if (t == "half3x4")  { outLayout = {24, 8,  DT::DT_FLOAT_ARRAY, DT::DT_FLOAT_ARRAY}; return true; }
            if (t == "half4x2")  { outLayout = {16, 4,  DT::DT_FLOAT_ARRAY, DT::DT_FLOAT_ARRAY}; return true; }
            if (t == "half4x3")  { outLayout = {32, 8,  DT::DT_FLOAT_ARRAY, DT::DT_FLOAT_ARRAY}; return true; }
            if (t == "half4x4")  { outLayout = {32, 8,  DT::DT_FLOAT_ARRAY, DT::DT_FLOAT_ARRAY}; return true; }

            return false;
        }

        bool lookupTextureType(const String &rawType, TEXTURE_TYPE &outType,
            bool &outIsMultisample, bool &outIsDepth, bool &outIs1DArray)
        {
            const String t = stripMetalNamespace(rawType);
            outIsMultisample = false;
            outIsDepth = false;
            outIs1DArray = false;
            if (t == "texture1d")
            {
                outType = TEXTURE_TYPE::TT_1D;
                return true;
            }
            if (t == "texture1d_array")
            {
                outType = TEXTURE_TYPE::TT_1D;
                outIs1DArray = true;
                return true;
            }
            if (t == "texture2d")
            {
                outType = TEXTURE_TYPE::TT_2D;
                return true;
            }
            if (t == "texture2d_ms")
            {
                outType = TEXTURE_TYPE::TT_2D;
                outIsMultisample = true;
                return true;
            }
            if (t == "depth2d")
            {
                outType = TEXTURE_TYPE::TT_2D;
                outIsDepth = true;
                return true;
            }
            if (t == "depth2d_ms")
            {
                outType = TEXTURE_TYPE::TT_2D;
                outIsMultisample = true;
                outIsDepth = true;
                return true;
            }
            if (t == "texture2d_array")
            {
                outType = TEXTURE_TYPE::TT_2D_ARRAY;
                return true;
            }
            if (t == "texture2d_ms_array")
            {
                outType = TEXTURE_TYPE::TT_2D_ARRAY;
                outIsMultisample = true;
                return true;
            }
            if (t == "depth2d_array")
            {
                outType = TEXTURE_TYPE::TT_2D_ARRAY;
                outIsDepth = true;
                return true;
            }
            if (t == "depth2d_ms_array")
            {
                outType = TEXTURE_TYPE::TT_2D_ARRAY;
                outIsMultisample = true;
                outIsDepth = true;
                return true;
            }
            if (t == "texture3d")
            {
                outType = TEXTURE_TYPE::TT_3D;
                return true;
            }
            if (t == "texturecube")
            {
                outType = TEXTURE_TYPE::TT_CUBE;
                return true;
            }
            if (t == "depthcube")
            {
                outType = TEXTURE_TYPE::TT_CUBE;
                outIsDepth = true;
                return true;
            }
            if (t == "texturecube_array")
            {
                outType = TEXTURE_TYPE::TT_CUBE_ARRAY;
                return true;
            }
            if (t == "depthcube_array")
            {
                outType = TEXTURE_TYPE::TT_CUBE_ARRAY;
                outIsDepth = true;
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

        /// 解析受支持的数组模板类型：array<T, N> / metal::array<T, N> / spvUnsafeArray<T, N>（允许嵌套）
        bool parseMemberTypeSpec(
            const std::vector<Token> &stmt,
            size_t &idx,
            String &outBaseType,
            std::vector<uint32_t> &outTemplateArrayDims,
            StructDef &def)
        {
            if (idx >= stmt.size() || stmt[idx].kind != TokenKind::kIdent)
            {
                def.hasUnsupportedLayout = true;
                def.unsupportedReason = "Expected member type identifier in struct '" + def.name + "'";
                def.errorLine = (idx < stmt.size()) ? stmt[idx].line : def.line;
                def.errorCol = (idx < stmt.size()) ? stmt[idx].col : def.col;
                return false;
            }

            const uint32_t typeLine = stmt[idx].line;
            const uint32_t typeCol = stmt[idx].col;
            String typeName = stmt[idx].text;
            ++idx;
            while (idx + 1 < stmt.size() && stmt[idx].text == "::" && stmt[idx + 1].kind == TokenKind::kIdent)
            {
                typeName += "::";
                typeName += stmt[idx + 1].text;
                idx += 2;
            }

            const String stripped = stripMetalNamespace(typeName);
            if (idx < stmt.size() && stmt[idx].text == "<")
            {
                if (stripped != "array" && stripped != "spvUnsafeArray")
                {
                    def.hasUnsupportedLayout = true;
                    def.unsupportedReason = "Unsupported template member type '" + typeName + "' in struct '" + def.name + "'";
                    def.errorLine = typeLine;
                    def.errorCol = typeCol;
                    return false;
                }

                // 匹配最外层 < ... >
                const size_t openAngle = idx;
                int depth = 1;
                ++idx;
                while (idx < stmt.size() && depth > 0)
                {
                    if (stmt[idx].text == "<") ++depth;
                    else if (stmt[idx].text == ">") --depth;
                    ++idx;
                }
                if (depth != 0)
                {
                    def.hasUnsupportedLayout = true;
                    def.unsupportedReason = "Unclosed template parameter list for '" + typeName + "' in struct '" + def.name + "'";
                    def.errorLine = typeLine;
                    def.errorCol = typeCol;
                    return false;
                }
                const size_t closeAngle = idx - 1;

                // 在 (openAngle, closeAngle) 内找到顶层逗号，分隔 <ElemType, N>
                size_t commaPos = std::string::npos;
                int innerAngle = 0;
                for (size_t k = openAngle + 1; k < closeAngle; ++k)
                {
                    if (stmt[k].text == "<") ++innerAngle;
                    else if (stmt[k].text == ">") { if (innerAngle > 0) --innerAngle; }
                    else if (innerAngle == 0 && stmt[k].text == ",")
                    {
                        if (commaPos != std::string::npos)
                        {
                            def.hasUnsupportedLayout = true;
                            def.unsupportedReason = "Too many template arguments for '" + typeName + "' in struct '" + def.name + "'";
                            def.errorLine = stmt[k].line;
                            def.errorCol = stmt[k].col;
                            return false;
                        }
                        commaPos = k;
                    }
                }
                if (commaPos == std::string::npos || commaPos == openAngle + 1 || commaPos + 2 != closeAngle)
                {
                    def.hasUnsupportedLayout = true;
                    def.unsupportedReason = "Invalid array template arguments for '" + typeName + "' in struct '" + def.name + "'";
                    def.errorLine = typeLine;
                    def.errorCol = typeCol;
                    return false;
                }

                uint32_t dim = 0;
                if (!parseUnsignedInt(stmt[commaPos + 1], dim) || dim == 0)
                {
                    def.hasUnsupportedLayout = true;
                    def.unsupportedReason = "Invalid array template length in struct '" + def.name + "'";
                    def.errorLine = stmt[commaPos + 1].line;
                    def.errorCol = stmt[commaPos + 1].col;
                    return false;
                }

                if (outTemplateArrayDims.size() >= kMaxArrayDimensions)
                {
                    def.hasUnsupportedLayout = true;
                    def.unsupportedReason = "Array nesting exceeds limit in struct '" + def.name + "'";
                    def.errorLine = typeLine;
                    def.errorCol = typeCol;
                    return false;
                }
                outTemplateArrayDims.push_back(dim);

                std::vector<Token> innerTokens(stmt.begin() + openAngle + 1, stmt.begin() + commaPos);
                size_t innerIdx = 0;
                if (!parseMemberTypeSpec(innerTokens, innerIdx, outBaseType, outTemplateArrayDims, def))
                {
                    return false;
                }
                if (innerIdx != innerTokens.size())
                {
                    def.hasUnsupportedLayout = true;
                    def.unsupportedReason = "Unexpected token in array element type in struct '" + def.name + "'";
                    def.errorLine = innerTokens[innerIdx].line;
                    def.errorCol = innerTokens[innerIdx].col;
                    return false;
                }
                return true;
            }

            outBaseType = typeName;
            return true;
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
                uint32_t nestedLine = tokens[pos].line;
                uint32_t nestedCol = tokens[pos].col;
                while (pos < bodyEnd)
                {
                    if (tokens[pos].text == "{")
                    {
                        if (!foundNestedBrace)
                        {
                            nestedLine = tokens[pos].line;
                            nestedCol = tokens[pos].col;
                        }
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
                    def.errorLine = nestedLine;
                    def.errorCol = nestedCol;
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
                            def.unsupportedReason = "Malformed attribute inside struct '" + def.name + "'";
                            def.errorLine = tokens[k].line;
                            def.errorCol = tokens[k].col;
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

                // 检查不支持的关键字/符号：alignas / union / struct / typedef / using / * / & / : / =
                for (const auto &tok : stmt)
                {
                    if (tok.kind == TokenKind::kIdent &&
                        (tok.text == "alignas" || tok.text == "union" || tok.text == "struct" ||
                         tok.text == "typedef" || tok.text == "using" || tok.text == "static" ||
                         tok.text == "device" || tok.text == "constant" || tok.text == "threadgroup"))
                    {
                        def.hasUnsupportedLayout = true;
                        def.unsupportedReason = "Unsupported member qualifier '" + tok.text + "' in struct '" + def.name + "'";
                        def.errorLine = tok.line;
                        def.errorCol = tok.col;
                        return;
                    }
                    if (tok.kind == TokenKind::kSymbol &&
                        (tok.text == "*" || tok.text == "&" || tok.text == ":" || tok.text == "=" ||
                         tok.text == "(" || tok.text == ")"))
                    {
                        def.hasUnsupportedLayout = true;
                        def.unsupportedReason = "Unsupported member syntax '" + tok.text + "' in struct '" + def.name + "'";
                        def.errorLine = tok.line;
                        def.errorCol = tok.col;
                        return;
                    }
                }

                // 解析成员类型（支持 metal:: 前缀及 array<T, N> / spvUnsafeArray<T, N>）
                size_t idx = 0;
                String memberType;
                std::vector<uint32_t> templateArrayDims;
                if (!parseMemberTypeSpec(stmt, idx, memberType, templateArrayDims, def))
                {
                    return;
                }

                if (idx >= stmt.size())
                {
                    def.hasUnsupportedLayout = true;
                    def.unsupportedReason = "Missing member name in struct '" + def.name + "'";
                    def.errorLine = stmt.back().line;
                    def.errorCol = stmt.back().col;
                    return;
                }

                // 解析一个或多个逗号分隔的声明器：name、name[N]、name[D0][D1]...
                while (idx < stmt.size())
                {
                    if (stmt[idx].kind != TokenKind::kIdent)
                    {
                        def.hasUnsupportedLayout = true;
                        def.unsupportedReason = "Expected member name in struct '" + def.name + "'";
                        def.errorLine = stmt[idx].line;
                        def.errorCol = stmt[idx].col;
                        return;
                    }

                    StructMemberDef member;
                    member.typeName = memberType;
                    member.name = stmt[idx].text;
                    member.line = stmt[idx].line;
                    member.col = stmt[idx].col;
                    ++idx;

                    // 先收集声明器后缀维 [D0][D1]...（在 C++/MSL 中后缀维位于外层）
                    std::vector<uint32_t> suffixDims;
                    while (idx < stmt.size() && stmt[idx].text == "[")
                    {
                        const uint32_t bracketLine = stmt[idx].line;
                        const uint32_t bracketCol = stmt[idx].col;
                        if (idx + 2 >= stmt.size() || stmt[idx + 2].text != "]")
                        {
                            def.hasUnsupportedLayout = true;
                            def.unsupportedReason = "Unsupported array dimension expression for member '" + member.name + "'";
                            def.errorLine = bracketLine;
                            def.errorCol = bracketCol;
                            return;
                        }
                        uint32_t count = 0;
                        if (!parseUnsignedInt(stmt[idx + 1], count) || count == 0)
                        {
                            def.hasUnsupportedLayout = true;
                            def.unsupportedReason = "Invalid array length for member '" + member.name + "'";
                            def.errorLine = stmt[idx + 1].line;
                            def.errorCol = stmt[idx + 1].col;
                            return;
                        }
                        suffixDims.push_back(count);
                        idx += 3;

                        if (suffixDims.size() + templateArrayDims.size() > kMaxArrayDimensions)
                        {
                            def.hasUnsupportedLayout = true;
                            def.unsupportedReason = "Array nesting exceeds max dimensions for member '" + member.name + "'";
                            def.errorLine = bracketLine;
                            def.errorCol = bracketCol;
                            return;
                        }
                    }

                    member.arrayDims = suffixDims;
                    member.arrayDims.insert(member.arrayDims.end(), templateArrayDims.begin(), templateArrayDims.end());
                    def.members.push_back(std::move(member));

                    if (idx < stmt.size())
                    {
                        if (stmt[idx].text == ",")
                        {
                            ++idx;
                            if (idx >= stmt.size())
                            {
                                def.hasUnsupportedLayout = true;
                                def.unsupportedReason = "Trailing comma in struct member declaration";
                                def.errorLine = stmt.back().line;
                                def.errorCol = stmt.back().col;
                                return;
                            }
                        }
                        else
                        {
                            def.hasUnsupportedLayout = true;
                            def.unsupportedReason = "Unexpected token '" + stmt[idx].text + "' in struct '" + def.name + "'";
                            def.errorLine = stmt[idx].line;
                            def.errorCol = stmt[idx].col;
                            return;
                        }
                    }
                }
            }
        }

        /// 递归计算结构体整体布局与成员布局树（含嵌套结构体、多维数组步长、尾部对齐、溢出与递归深度校验）
        bool computeStructLayoutTree(
            const String &structName,
            uint32_t refLine,
            uint32_t refCol,
            const std::unordered_map<String, StructDef> &structs,
            std::unordered_set<String> &visiting,
            uint32_t depth,
            uint32_t &outSize,
            uint32_t &outAlign,
            std::vector<MetalMSLMemberLayout> &outMembers,
            ParseError &outError)
        {
            outMembers.clear();

            if (depth > kMaxStructRecursionDepth)
            {
                outError = {structName, refLine, refCol, "Struct nesting depth exceeds limit"};
                return false;
            }

            const auto it = structs.find(structName);
            if (it == structs.end())
            {
                outError = {structName, refLine, refCol, "Unknown or undefined struct type '" + structName + "'"};
                return false;
            }

            const StructDef &def = it->second;
            if (def.hasUnsupportedLayout)
            {
                outError = {def.name, def.errorLine, def.errorCol, def.unsupportedReason};
                return false;
            }
            if (def.members.empty())
            {
                outError = {def.name, def.line, def.col, "Constant buffer struct '" + structName + "' has no members"};
                return false;
            }
            if (!visiting.insert(structName).second)
            {
                outError = {structName, refLine, refCol, "Cyclic struct reference detected for '" + structName + "'"};
                return false;
            }

            uint32_t offset = 0;
            uint32_t maxAlign = 1;
            std::unordered_set<String> seenMemberNames;

            for (const auto &member : def.members)
            {
                if (!seenMemberNames.insert(member.name).second)
                {
                    outError = {member.name, member.line, member.col,
                        "Duplicate member name '" + member.name + "' in struct '" + structName + "'"};
                    visiting.erase(structName);
                    return false;
                }

                uint32_t elemSize = 0;
                uint32_t elemAlign = 0;
                bool isStruct = false;
                std::vector<MetalMSLMemberLayout> subMembers;

                TypeLayout builtin {};
                if (lookupBuiltinTypeLayout(member.typeName, builtin))
                {
                    elemSize = builtin.size;
                    elemAlign = builtin.align;
                }
                else
                {
                    isStruct = true;
                    if (!computeStructLayoutTree(
                        stripMetalNamespace(member.typeName),
                        member.line, member.col,
                        structs, visiting, depth + 1,
                        elemSize, elemAlign, subMembers, outError))
                    {
                        visiting.erase(structName);
                        return false;
                    }
                }

                uint32_t baseStride = 0;
                if (!checkedAlignUp(elemSize, elemAlign, baseStride) || baseStride == 0)
                {
                    outError = {member.name, member.line, member.col,
                        "Element stride overflow for member '" + member.name + "' in struct '" + structName + "'"};
                    visiting.erase(structName);
                    return false;
                }

                // 核算每维数组步长与总大小（arrayDims[0] 最外层，arrayDims.back() 最内层）
                uint32_t totalSize = elemSize;
                std::vector<uint32_t> arrayStrides;
                if (!member.arrayDims.empty())
                {
                    arrayStrides.resize(member.arrayDims.size(), 0);
                    uint32_t curStride = baseStride;
                    for (size_t d = member.arrayDims.size(); d > 0; --d)
                    {
                        const size_t dimIdx = d - 1;
                        const uint32_t dimLen = member.arrayDims[dimIdx];
                        arrayStrides[dimIdx] = curStride;
                        if (dimLen == 0 || dimLen > std::numeric_limits<uint32_t>::max() / curStride)
                        {
                            outError = {member.name, member.line, member.col,
                                "Array size overflow for member '" + member.name + "' in struct '" + structName + "'"};
                            visiting.erase(structName);
                            return false;
                        }
                        curStride *= dimLen;
                    }
                    totalSize = curStride;
                }

                if (!checkedAlignUp(offset, elemAlign, offset))
                {
                    outError = {member.name, member.line, member.col,
                        "Alignment offset overflow for member '" + member.name + "' in struct '" + structName + "'"};
                    visiting.erase(structName);
                    return false;
                }
                if (offset > std::numeric_limits<uint32_t>::max() - totalSize)
                {
                    outError = {member.name, member.line, member.col,
                        "Offset overflow for member '" + member.name + "' in struct '" + structName + "'"};
                    visiting.erase(structName);
                    return false;
                }

                MetalMSLMemberLayout ml;
                ml.name = member.name;
                ml.offset = offset;
                ml.size = totalSize;
                ml.align = elemAlign;
                ml.arrayDims = member.arrayDims;
                ml.arrayStrides = std::move(arrayStrides);
                ml.isStruct = isStruct;
                ml.structMembers = std::move(subMembers);
                outMembers.push_back(std::move(ml));

                offset += totalSize;
                if (elemAlign > maxAlign)
                {
                    maxAlign = elemAlign;
                }
            }

            visiting.erase(structName);
            outAlign = maxAlign;
            if (!checkedAlignUp(offset, maxAlign, outSize))
            {
                outError = {structName, def.line, def.col,
                    "Tail alignment size overflow for struct '" + structName + "'"};
                return false;
            }
            return true;
        }

        /// 收集顶层结构体定义与 vertex / fragment / kernel 入口函数
        bool collectTopLevelDecls(
            const std::vector<Token> &tokens,
            std::unordered_map<String, StructDef> &outStructs,
            std::vector<EntryFunctionDef> &outEntries,
            ParseError &outError)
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

                // 跳过顶层 template<...> 声明（如 SPIRV-Cross 生成的 template<typename T, size_t Num> struct spvUnsafeArray）
                if (tokens[pos].kind == TokenKind::kIdent && tokens[pos].text == "template")
                {
                    const uint32_t tplLine = tokens[pos].line;
                    const uint32_t tplCol = tokens[pos].col;
                    size_t scan = pos + 1;
                    if (scan < tokens.size() && tokens[scan].text == "<")
                    {
                        int angleDepth = 1;
                        ++scan;
                        while (scan < tokens.size() && angleDepth > 0)
                        {
                            if (tokens[scan].text == "<") ++angleDepth;
                            else if (tokens[scan].text == ">") --angleDepth;
                            ++scan;
                        }
                        if (angleDepth != 0)
                        {
                            outError = {"template", tplLine, tplCol, "Unclosed template parameter list"};
                            return false;
                        }
                        // 跳过后续模板 struct/函数体直到对应 ';' 或 '}'
                        while (scan < tokens.size())
                        {
                            if (tokens[scan].text == "{")
                            {
                                int depth = 1;
                                ++scan;
                                while (scan < tokens.size() && depth > 0)
                                {
                                    if (tokens[scan].text == "{") ++depth;
                                    else if (tokens[scan].text == "}") --depth;
                                    ++scan;
                                }
                                if (depth != 0)
                                {
                                    outError = {"template", tplLine, tplCol, "Unclosed template declaration body"};
                                    return false;
                                }
                                if (scan < tokens.size() && tokens[scan].text == ";")
                                {
                                    ++scan;
                                }
                                break;
                            }
                            if (tokens[scan].text == ";")
                            {
                                ++scan;
                                break;
                            }
                            ++scan;
                        }
                        pos = scan;
                        continue;
                    }
                }

                // 顶层 struct 定义
                if (tokens[pos].kind == TokenKind::kIdent && tokens[pos].text == "struct")
                {
                    if (pos + 2 < tokens.size() && tokens[pos + 1].kind == TokenKind::kIdent && tokens[pos + 2].text == "{")
                    {
                        const String name = tokens[pos + 1].text;
                        const uint32_t structLine = tokens[pos + 1].line;
                        const uint32_t structCol = tokens[pos + 1].col;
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
                            outError = {name, structLine, structCol, "Unclosed struct definition '" + name + "'"};
                            return false;
                        }
                        const size_t bodyEnd = scan - 1;
                        StructDef def;
                        def.name = name;
                        def.line = structLine;
                        def.col = structCol;
                        parseStructBody(tokens, bodyStart, bodyEnd, def);
                        outStructs[name] = std::move(def);
                        pos = scan;
                        continue;
                    }
                }

                // 顶层 vertex / fragment / kernel 入口函数
                if (tokens[pos].kind == TokenKind::kIdent &&
                    (tokens[pos].text == "vertex" || tokens[pos].text == "fragment" || tokens[pos].text == "kernel"))
                {
                    SHADER_STAGE fnStage = SHADER_STAGE::kUnknown;
                    if (tokens[pos].text == "vertex") fnStage = SHADER_STAGE::kVertex;
                    else if (tokens[pos].text == "fragment") fnStage = SHADER_STAGE::kPixel;
                    else fnStage = SHADER_STAGE::kCompute;

                    const uint32_t stageLine = tokens[pos].line;
                    const uint32_t stageCol = tokens[pos].col;

                    // 向前查找紧跟 '(' 的函数名标识符（跳过返回类型和 [[...]] 属性）
                    size_t scan = pos + 1;
                    size_t openParenPos = std::string::npos;
                    int angleDepth = 0;
                    while (scan < tokens.size())
                    {
                        if (scan + 1 < tokens.size() && tokens[scan].text == "[" && tokens[scan + 1].text == "[")
                        {
                            const uint32_t attrLine = tokens[scan].line;
                            const uint32_t attrCol = tokens[scan].col;
                            if (!skipDoubleBracketAttr(tokens, scan))
                            {
                                outError = {"<entry>", attrLine, attrCol, "Malformed attribute in function signature"};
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
                        const uint32_t fnLine = tokens[openParenPos - 1].line;
                        const uint32_t fnCol = tokens[openParenPos - 1].col;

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
                            outError = {fnName, fnLine, fnCol, "Unclosed parameter list for function '" + fnName + "'"};
                            return false;
                        }
                        const size_t closeParenPos = p - 1;

                        // 跳过可能的函数级 [[...]]
                        size_t afterParen = closeParenPos + 1;
                        while (afterParen + 1 < tokens.size() &&
                            tokens[afterParen].text == "[" && tokens[afterParen + 1].text == "[")
                        {
                            if (!skipDoubleBracketAttr(tokens, afterParen))
                            {
                                outError = {fnName, tokens[afterParen].line, tokens[afterParen].col,
                                    "Malformed trailing attribute on function '" + fnName + "'"};
                                return false;
                            }
                        }

                        EntryFunctionDef entry;
                        entry.stage = fnStage;
                        entry.name = fnName;
                        entry.line = fnLine;
                        entry.col = fnCol;
                        entry.paramTokens.assign(tokens.begin() + openParenPos + 1, tokens.begin() + closeParenPos);

                        if (afterParen < tokens.size() && tokens[afterParen].text == "{")
                        {
                            entry.hasBody = true;
                            const size_t bodyStart = afterParen + 1;
                            size_t bodyScan = bodyStart;
                            int depth = 1;
                            while (bodyScan < tokens.size() && depth > 0)
                            {
                                if (tokens[bodyScan].text == "{") ++depth;
                                else if (tokens[bodyScan].text == "}") --depth;
                                ++bodyScan;
                            }
                            if (depth != 0)
                            {
                                outError = {fnName, stageLine, stageCol, "Unclosed function body for '" + fnName + "'"};
                                return false;
                            }
                            entry.bodyTokens.assign(tokens.begin() + bodyStart, tokens.begin() + (bodyScan - 1));
                            outEntries.push_back(std::move(entry));
                            pos = bodyScan;
                            continue;
                        }

                        outEntries.push_back(std::move(entry));
                        pos = afterParen;
                        continue;
                    }
                }

                ++pos;
            }

            return true;
        }

        bool parseLogicalRegisterName(const String &name, char prefix, uint32_t &outSlot, bool &outCounter)
        {
            outSlot = 0;
            outCounter = false;
            if (name.size() < 2 || name[0] != prefix)
            {
                return false;
            }

            size_t i = 1;
            if (i >= name.size() || name[i] < '0' || name[i] > '9')
            {
                return false;
            }

            uint32_t slot = 0;
            while (i < name.size() && name[i] >= '0' && name[i] <= '9')
            {
                slot = slot * 10u + static_cast<uint32_t>(name[i] - '0');
                ++i;
            }

            if (i == name.size())
            {
                outSlot = slot;
                return true;
            }

            if (name.compare(i, String::npos, "_counter") == 0)
            {
                outSlot = slot;
                outCounter = true;
                return true;
            }
            return false;
        }

        const EntryFunctionDef *selectEntryFunction(
            const std::vector<EntryFunctionDef> &entries,
            SHADER_STAGE stage)
        {
            const char *vsPriority[] = { "main0", "main", "vertex_main", "vs_main", nullptr };
            const char *psPriority[] = { "main0", "main", "fragment_main", "ps_main", nullptr };
            const char *csPriority[] = { "main0", "main", "compute_main", "cs_main", nullptr };
            const char **candidates = vsPriority;
            if (stage == SHADER_STAGE::kPixel)
            {
                candidates = psPriority;
            }
            else if (stage == SHADER_STAGE::kCompute)
            {
                candidates = csPriority;
            }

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
            uint32_t line {1};
            uint32_t col  {1};
        };

        /// 解析单个函数参数中的 [[...]] 属性和去掉属性后的 token
        bool parseSingleParam(
            const std::vector<Token> &paramTokens,
            std::vector<Token> &outDeclTokens,
            std::vector<ParsedAttr> &outAttrs,
            ParseError &outError)
        {
            outDeclTokens.clear();
            outAttrs.clear();

            for (size_t i = 0; i < paramTokens.size();)
            {
                if (i + 1 < paramTokens.size() && paramTokens[i].text == "[" && paramTokens[i + 1].text == "[")
                {
                    const uint32_t attrLine = paramTokens[i].line;
                    const uint32_t attrCol = paramTokens[i].col;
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
                        outError = {"<attr>", attrLine, attrCol, "Unclosed [[...]] attribute in entry parameter"};
                        return false;
                    }

                    if (attrStart < attrEnd && paramTokens[attrStart].kind == TokenKind::kIdent)
                    {
                        ParsedAttr attr;
                        attr.name = paramTokens[attrStart].text;
                        attr.line = paramTokens[attrStart].line;
                        attr.col = paramTokens[attrStart].col;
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

        /// 提取声明中的地址空间、主类型名、模板参数 token、变量名与指针/引用标记
        bool extractTypeAndVarName(
            const std::vector<Token> &declTokens,
            String &outAddressSpace,
            String &outBaseType,
            std::vector<Token> &outTemplateTokens,
            String &outVarName,
            uint32_t &outVarLine,
            uint32_t &outVarCol,
            bool &outIsPointerOrRef,
            ParseError &outError)
        {
            outAddressSpace.clear();
            outBaseType.clear();
            outTemplateTokens.clear();
            outVarName.clear();
            outVarLine = 1;
            outVarCol = 1;
            outIsPointerOrRef = false;

            if (declTokens.empty())
            {
                outError = {"<param>", 1, 1, "Empty parameter declaration"};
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
                outError = {"<param>", declTokens[0].line, declTokens[0].col,
                    "Parameter declaration missing variable name"};
                return false;
            }
            outVarName = declTokens[varIdx].text;
            outVarLine = declTokens[varIdx].line;
            outVarCol = declTokens[varIdx].col;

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
                    // 收集模板参数 <...>
                    if (i < varIdx && declTokens[i].text == "<")
                    {
                        const uint32_t openLine = declTokens[i].line;
                        const uint32_t openCol = declTokens[i].col;
                        int depth = 1;
                        ++i;
                        while (i < varIdx && depth > 0)
                        {
                            if (declTokens[i].text == "<") ++depth;
                            else if (declTokens[i].text == ">") --depth;
                            if (depth > 0)
                            {
                                outTemplateTokens.push_back(declTokens[i]);
                            }
                            ++i;
                        }
                        if (depth != 0)
                        {
                            outError = {outVarName, openLine, openCol,
                                "Unclosed template argument list on parameter '" + outVarName + "'"};
                            return false;
                        }
                    }
                    continue;
                }
                ++i;
            }

            if (outBaseType.empty())
            {
                outError = {outVarName, outVarLine, outVarCol,
                    "Parameter '" + outVarName + "' missing type name"};
                return false;
            }
            return true;
        }

        /// 检查纹理模板参数是否声明了可写访问权限（access::write / access::read_write）
        bool hasWritableTextureAccess(const std::vector<Token> &templateTokens)
        {
            for (const auto &tok : templateTokens)
            {
                if (tok.kind == TokenKind::kIdent &&
                    (tok.text == "write" || tok.text == "read_write"))
                {
                    return true;
                }
            }
            return false;
        }

        struct RawSamplerDecl
        {
            String   rawName;
            uint32_t slot {0};
            uint32_t line {1};
            uint32_t col  {1};
        };

        /// 扫描入口函数体中的 tex.sample / sample_compare / gather / gather_compare(samp, ...) 采样关系
        void collectBodySamplingRelations(
            const std::vector<Token> &bodyTokens,
            const std::unordered_set<String> &textureNames,
            const std::unordered_set<String> &samplerRawNames,
            std::unordered_map<String, std::unordered_set<String>> &outTexToSamplers,
            std::unordered_map<String, std::unordered_set<String>> &outSamplerToTextures)
        {
            outTexToSamplers.clear();
            outSamplerToTextures.clear();

            for (size_t i = 0; i + 4 < bodyTokens.size(); ++i)
            {
                if (bodyTokens[i].kind != TokenKind::kIdent)
                {
                    continue;
                }
                if (bodyTokens[i + 1].text != ".")
                {
                    continue;
                }
                const String &method = bodyTokens[i + 2].text;
                if (bodyTokens[i + 2].kind != TokenKind::kIdent ||
                    (method != "sample" && method != "sample_compare" &&
                     method != "gather" && method != "gather_compare"))
                {
                    continue;
                }
                if (bodyTokens[i + 3].text != "(")
                {
                    continue;
                }
                if (bodyTokens[i + 4].kind != TokenKind::kIdent)
                {
                    continue;
                }

                const String &texName = bodyTokens[i].text;
                const String &sampName = bodyTokens[i + 4].text;
                if (textureNames.count(texName) != 0 && samplerRawNames.count(sampName) != 0)
                {
                    outTexToSamplers[texName].insert(sampName);
                    outSamplerToTextures[sampName].insert(texName);
                }
            }
        }

        /// 按名称约定与可验证的函数体采样关系确定每个采样器的 pairedName，检出配对歧义
        bool resolveSamplerPairings(
            SHADER_STAGE stage,
            const String &entryName,
            const std::vector<Token> &bodyTokens,
            const std::vector<MetalMSLTextureReflection> &textures,
            const std::vector<RawSamplerDecl> &rawSamplers,
            std::vector<MetalMSLSamplerReflection> &outSamplers)
        {
            outSamplers.clear();
            if (rawSamplers.empty())
            {
                return true;
            }

            std::unordered_set<String> textureNames;
            for (const auto &tex : textures)
            {
                textureNames.insert(tex.name);
            }

            std::unordered_set<String> samplerRawNames;
            for (const auto &samp : rawSamplers)
            {
                samplerRawNames.insert(samp.rawName);
            }

            std::unordered_map<String, std::unordered_set<String>> texToSamplers;
            std::unordered_map<String, std::unordered_set<String>> samplerToTextures;
            collectBodySamplingRelations(bodyTokens, textureNames, samplerRawNames, texToSamplers, samplerToTextures);

            static const String kSamplerPrefix = "sampler";

            // 记录按标准前缀 sampler<Tex> 显式归属到纹理的采样器
            std::unordered_map<String, String> explicitOwnerForTex;
            for (const auto &samp : rawSamplers)
            {
                if (samp.rawName.size() > kSamplerPrefix.size() &&
                    samp.rawName.compare(0, kSamplerPrefix.size(), kSamplerPrefix) == 0)
                {
                    const String suffix = samp.rawName.substr(kSamplerPrefix.size());
                    if (textureNames.count(suffix) != 0)
                    {
                        explicitOwnerForTex[suffix] = samp.rawName;
                    }
                }
            }

            // 预检：对于每个纹理，统计函数体中仅服务于该纹理的非标准命名采样器数量（>1 则歧义）
            std::unordered_map<String, std::vector<const RawSamplerDecl *>> exclusiveCustomSamplersPerTex;
            for (const auto &samp : rawSamplers)
            {
                const bool hasPrefix = (samp.rawName.size() > kSamplerPrefix.size() &&
                    samp.rawName.compare(0, kSamplerPrefix.size(), kSamplerPrefix) == 0);
                if (hasPrefix)
                {
                    continue;
                }
                const auto it = samplerToTextures.find(samp.rawName);
                if (it != samplerToTextures.end() && it->second.size() == 1)
                {
                    const String &onlyTex = *it->second.begin();
                    exclusiveCustomSamplersPerTex[onlyTex].push_back(&samp);
                }
            }

            for (const auto &kv : exclusiveCustomSamplersPerTex)
            {
                const String &texName = kv.first;
                const auto &cands = kv.second;
                if (cands.size() > 1)
                {
                    logReflectError(stage, entryName, cands[1]->line, cands[1]->col,
                        "Ambiguous sampler pairing for texture '" + texName +
                        "': multiple exclusive samplers ('" + cands[0]->rawName + "', '" + cands[1]->rawName + "')");
                    return false;
                }
                if (cands.size() == 1 && explicitOwnerForTex.count(texName) != 0)
                {
                    logReflectError(stage, entryName, cands[0]->line, cands[0]->col,
                        "Ambiguous sampler pairing for texture '" + texName +
                        "': conflicts with named sampler '" + explicitOwnerForTex[texName] + "'");
                    return false;
                }
            }

            std::unordered_set<String> usedPairedNames;
            for (const auto &samp : rawSamplers)
            {
                const bool hasPrefix = (samp.rawName.size() > kSamplerPrefix.size() &&
                    samp.rawName.compare(0, kSamplerPrefix.size(), kSamplerPrefix) == 0);

                String pairedName;
                if (hasPrefix)
                {
                    const String suffix = samp.rawName.substr(kSamplerPrefix.size());
                    if (textureNames.count(suffix) != 0)
                    {
                        // 标准 sampler<TexName>：若函数体里只采样了其它纹理而从未采样 TexName，判为配对歧义
                        const auto useIt = samplerToTextures.find(samp.rawName);
                        if (useIt != samplerToTextures.end() &&
                            !useIt->second.empty() &&
                            useIt->second.count(suffix) == 0)
                        {
                            logReflectError(stage, entryName, samp.line, samp.col,
                                "Ambiguous sampler pairing: '" + samp.rawName +
                                "' name implies texture '" + suffix + "' but samples another texture");
                            return false;
                        }
                        pairedName = suffix;
                    }
                    else
                    {
                        // 独立/共享命名采样器（如 samplerLinearClamp -> LinearClamp）
                        pairedName = suffix;
                    }
                }
                else
                {
                    const auto useIt = samplerToTextures.find(samp.rawName);
                    if (useIt != samplerToTextures.end() && useIt->second.size() == 1)
                    {
                        const String &onlyTex = *useIt->second.begin();
                        if (textureNames.count(samp.rawName) != 0 && samp.rawName != onlyTex)
                        {
                            logReflectError(stage, entryName, samp.line, samp.col,
                                "Ambiguous sampler pairing: sampler '" + samp.rawName +
                                "' collides with texture name while sampling '" + onlyTex + "'");
                            return false;
                        }
                        pairedName = onlyTex;
                    }
                    else if (useIt != samplerToTextures.end() && useIt->second.size() > 1)
                    {
                        // 共享采样器：多个纹理共同使用
                        if (textureNames.count(samp.rawName) != 0)
                        {
                            logReflectError(stage, entryName, samp.line, samp.col,
                                "Ambiguous shared sampler name '" + samp.rawName +
                                "' collides with an existing texture name");
                            return false;
                        }
                        pairedName = samp.rawName;
                    }
                    else
                    {
                        // 未在入口函数体直接调用 .sample（可能传入辅助函数或独立声明）
                        pairedName = samp.rawName;
                    }
                }

                if (!usedPairedNames.insert(pairedName).second)
                {
                    logReflectError(stage, entryName, samp.line, samp.col,
                        "Ambiguous or duplicate sampler pairing targeting '" + pairedName +
                        "' from sampler '" + samp.rawName + "'");
                    return false;
                }

                outSamplers.push_back(MetalMSLSamplerReflection{samp.rawName, pairedName, samp.slot});
            }

            return true;
        }

        TResult parseMSLInternal(
            const char *source,
            size_t length,
            SHADER_STAGE stage,
            ParsedMSLResult &outResult)
        {
            if (stage == SHADER_STAGE::kHull ||
                stage == SHADER_STAGE::kDomain ||
                stage == SHADER_STAGE::kGeometry)
            {
                logReflectError(stage, "<stage>", 1, 1,
                    "Shader stage is unsupported in Metal reflection (HS/DS/GS unsupported)");
                return T3D_ERR_NOT_IMPLEMENT;
            }

            if (stage != SHADER_STAGE::kVertex && stage != SHADER_STAGE::kPixel
                && stage != SHADER_STAGE::kCompute)
            {
                logReflectError(stage, "<stage>", 1, 1,
                    "Invalid shader stage for Metal MSL reflection");
                return T3D_ERR_METAL_SHADER;
            }

            if (source == nullptr || length == 0)
            {
                logReflectError(stage, "<source>", 1, 1, "Shader source pointer is null or length is zero");
                return T3D_ERR_METAL_SHADER;
            }

            uint32_t utf8Line = 1;
            uint32_t utf8Col = 1;
            if (!validateUtf8(source, length, utf8Line, utf8Col))
            {
                logReflectError(stage, "<source>", utf8Line, utf8Col,
                    "Invalid UTF-8 sequence or embedded NUL byte in MSL source");
                return T3D_ERR_METAL_SHADER;
            }

            std::vector<Token> tokens;
            ParseError err;
            if (!tokenizeMSL(source, length, tokens, err))
            {
                logReflectError(stage, err.name, err.line, err.col, err.message);
                return T3D_ERR_METAL_SHADER;
            }

            std::unordered_map<String, StructDef> structs;
            std::vector<EntryFunctionDef> entries;
            if (!collectTopLevelDecls(tokens, structs, entries, err))
            {
                logReflectError(stage, err.name, err.line, err.col, err.message);
                return T3D_ERR_METAL_SHADER;
            }

            const EntryFunctionDef *entry = selectEntryFunction(entries, stage);
            if (entry == nullptr)
            {
                // 若源码中存在 kernel 入口而请求图形阶段，给出更明确诊断
                bool hasKernel = false;
                uint32_t kLine = 1;
                uint32_t kCol = 1;
                String kName = "<entry>";
                for (const auto &e : entries)
                {
                    if (e.stage == SHADER_STAGE::kCompute)
                    {
                        hasKernel = true;
                        kLine = e.line;
                        kCol = e.col;
                        kName = e.name;
                        break;
                    }
                }
                if (hasKernel && stage != SHADER_STAGE::kCompute)
                {
                    logReflectError(stage, kName, kLine, kCol,
                        "No matching vertex/fragment entry found (only 'kernel' entry present)");
                }
                else if (stage == SHADER_STAGE::kCompute)
                {
                    logReflectError(stage, "<entry>", 1, 1,
                        "No matching compute entry function found (expected main0/main/compute_main/cs_main)");
                }
                else
                {
                    logReflectError(stage, "<entry>", 1, 1,
                        "No matching entry function found (expected main0/main/vertex_main/vs_main or fragment_main/ps_main)");
                }
                return T3D_ERR_METAL_SHADER;
            }

            ParsedMSLResult parsed;
            parsed.detail.stage = stage;
            parsed.detail.entryName = entry->name;

            std::unordered_set<uint32_t> usedBufferSlots;
            std::unordered_set<uint32_t> usedTextureSlots;
            std::unordered_set<uint32_t> usedSamplerSlots;
            std::unordered_set<String> usedConstantNames;
            std::unordered_set<String> usedTextureNames;
            std::unordered_set<String> usedRawSamplerNames;
            std::vector<RawSamplerDecl> rawSamplers;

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
                if (!parseSingleParam(paramTokens, declTokens, attrs, err))
                {
                    logReflectError(stage, entry->name, err.line, err.col, err.message);
                    return T3D_ERR_METAL_SHADER;
                }

                const ParsedAttr *bufferAttr = nullptr;
                const ParsedAttr *textureAttr = nullptr;
                const ParsedAttr *samplerAttr = nullptr;
                uint32_t resourceAttrCount = 0;
                for (const auto &a : attrs)
                {
                    if (a.name == "buffer")
                    {
                        bufferAttr = &a;
                        ++resourceAttrCount;
                    }
                    else if (a.name == "texture")
                    {
                        textureAttr = &a;
                        ++resourceAttrCount;
                    }
                    else if (a.name == "sampler")
                    {
                        samplerAttr = &a;
                        ++resourceAttrCount;
                    }
                }

                if (resourceAttrCount == 0)
                {
                    // stage_in / vertex_id / instance_id 等非资源绑定参数
                    continue;
                }

                if (resourceAttrCount > 1)
                {
                    logReflectError(stage, entry->name, paramTokens[0].line, paramTokens[0].col,
                        "Parameter carries multiple conflicting resource binding attributes");
                    return T3D_ERR_METAL_SHADER;
                }

                String addressSpace;
                String baseType;
                std::vector<Token> templateTokens;
                String varName;
                uint32_t varLine = 1;
                uint32_t varCol = 1;
                bool isPtrOrRef = false;
                if (!extractTypeAndVarName(declTokens, addressSpace, baseType, templateTokens,
                    varName, varLine, varCol, isPtrOrRef, err))
                {
                    logReflectError(stage, entry->name, err.line, err.col, err.message);
                    return T3D_ERR_METAL_SHADER;
                }

                if (bufferAttr != nullptr)
                {
                    if (!bufferAttr->hasArg || !bufferAttr->argValid)
                    {
                        logReflectError(stage, varName, bufferAttr->line, bufferAttr->col,
                            "Invalid [[buffer(...)]] slot attribute");
                        return T3D_ERR_METAL_SHADER;
                    }

                    const uint32_t slot = bufferAttr->arg;
                    if (slot >= kMetalMaxConstantBufferSlots)
                    {
                        logReflectError(stage, varName, bufferAttr->line, bufferAttr->col,
                            "Buffer slot " + std::to_string(slot) + " exceeds CB limit " +
                            std::to_string(kMetalMaxConstantBufferSlots) + " (23..30 reserved for VB)");
                        return T3D_ERR_METAL_SHADER;
                    }
                    if (!usedBufferSlots.insert(slot).second)
                    {
                        logReflectError(stage, varName, bufferAttr->line, bufferAttr->col,
                            "Duplicate [[buffer(" + std::to_string(slot) + ")]] binding");
                        return T3D_ERR_METAL_SHADER;
                    }
                    if (addressSpace == "device")
                    {
                        if (!isPtrOrRef)
                        {
                            logReflectError(stage, varName, varLine, varCol,
                                "Device buffer parameter must be declared as pointer (*) or reference (&)");
                            return T3D_ERR_METAL_SHADER;
                        }

                        uint32_t logicalSlot = 0;
                        bool isCounter = false;
                        char prefix = 0;
                        if (parseLogicalRegisterName(varName, 't', logicalSlot, isCounter) && !isCounter)
                        {
                            prefix = 't';
                        }
                        else if (parseLogicalRegisterName(varName, 'u', logicalSlot, isCounter))
                        {
                            prefix = 'u';
                        }
                        else
                        {
                            logReflectError(stage, varName, varLine, varCol,
                                "Device buffer '" + varName + "' is missing logical t#/u# mapping (expected tN, uN or uN_counter)");
                            return T3D_ERR_METAL_SHADER;
                        }

                        if (prefix == 't' && stage == SHADER_STAGE::kCompute)
                        {
                            // compute SRV buffers use t#
                        }
                        else if (prefix == 't' && (stage == SHADER_STAGE::kVertex || stage == SHADER_STAGE::kPixel))
                        {
                            // graphics SRV buffers use t#
                        }

                        if (logicalSlot >= ((prefix == 'u') ? kMetalMaxUnorderedAccessSlots : kMetalMaxStructuredBufferSlots))
                        {
                            logReflectError(stage, varName, varLine, varCol,
                                "Logical buffer slot exceeds limit");
                            return T3D_ERR_METAL_SHADER;
                        }

                        MetalMSLDeviceBufferReflection dev;
                        dev.name = varName;
                        dev.metalSlot = slot;
                        dev.logicalSlot = logicalSlot;
                        dev.writable = (prefix == 'u') && !isCounter;
                        dev.readWrite = (prefix == 'u') && !isCounter;
                        dev.isCounter = isCounter;
                        dev.counterOfLogicalUAV = isCounter ? logicalSlot : 0;
                        dev.elementType = stripMetalNamespace(baseType);
                        parsed.detail.deviceBuffers.push_back(std::move(dev));
                        continue;
                    }
                    if (addressSpace != "constant")
                    {
                        logReflectError(stage, varName, varLine, varCol,
                            "Unsupported buffer address space '" + addressSpace + "' (expected 'constant' or 'device')");
                        return T3D_ERR_METAL_SHADER;
                    }
                    if (!isPtrOrRef)
                    {
                        logReflectError(stage, varName, varLine, varCol,
                            "Constant buffer parameter must be declared as reference (&) or pointer (*)");
                        return T3D_ERR_METAL_SHADER;
                    }

                    const String structKey = stripMetalNamespace(baseType);
                    const auto sIt = structs.find(structKey);
                    if (sIt == structs.end())
                    {
                        logReflectError(stage, structKey, varLine, varCol,
                            "Constant buffer struct '" + structKey + "' not found");
                        return T3D_ERR_METAL_SHADER;
                    }

                    std::unordered_set<String> visiting;
                    uint32_t structSize = 0;
                    uint32_t structAlign = 0;
                    std::vector<MetalMSLMemberLayout> memberLayouts;
                    if (!computeStructLayoutTree(structKey, varLine, varCol, structs, visiting, 0,
                        structSize, structAlign, memberLayouts, err))
                    {
                        logReflectError(stage, err.name, err.line, err.col, err.message);
                        return T3D_ERR_METAL_SHADER;
                    }

                    static const String kTypePrefix = "type_";
                    const bool hasTypePrefix = (structKey.compare(0, kTypePrefix.size(), kTypePrefix) == 0);
                    const String cbName = hasTypePrefix ? structKey.substr(kTypePrefix.size()) : structKey;

                    const StructDef &def = sIt->second;
                    for (size_t mIdx = 0; mIdx < def.members.size(); ++mIdx)
                    {
                        const StructMemberDef &memberDef = def.members[mIdx];
                        const MetalMSLMemberLayout &ml = memberLayouts[mIdx];

                        ShaderConstantParam::DATA_TYPE dataType = ShaderConstantParam::DATA_TYPE::DT_STRUCT;
                        TypeLayout builtin {};
                        if (lookupBuiltinTypeLayout(memberDef.typeName, builtin))
                        {
                            dataType = memberDef.arrayDims.empty() ? builtin.scalarType : builtin.arrayType;
                        }

                        String paramName = memberDef.name;
                        const String memberPrefix = cbName + "_";
                        if (hasTypePrefix && paramName.size() > memberPrefix.size() &&
                            paramName.compare(0, memberPrefix.size(), memberPrefix) == 0)
                        {
                            paramName = paramName.substr(memberPrefix.size());
                        }

                        if (!usedConstantNames.insert(paramName).second)
                        {
                            logReflectError(stage, paramName, memberDef.line, memberDef.col,
                                "Duplicate constant parameter name '" + paramName + "'");
                            return T3D_ERR_METAL_SHADER;
                        }

                        ReflectedConstant rc;
                        rc.cbufferName = cbName;
                        rc.paramName = paramName;
                        rc.bindingPoint = slot;
                        rc.offset = ml.offset;
                        rc.size = ml.size;
                        rc.dataType = dataType;
                        parsed.constants.push_back(std::move(rc));
                    }

                    MetalMSLBufferReflection bufRef;
                    bufRef.structName = structKey;
                    bufRef.cbufferName = cbName;
                    bufRef.varName = varName;
                    bufRef.slot = slot;
                    bufRef.bufferDataSize = structSize;
                    bufRef.bufferAlign = structAlign;
                    bufRef.members = std::move(memberLayouts);
                    parsed.detail.buffers.push_back(std::move(bufRef));
                }
                else if (textureAttr != nullptr)
                {
                    if (!textureAttr->hasArg || !textureAttr->argValid)
                    {
                        logReflectError(stage, varName, textureAttr->line, textureAttr->col,
                            "Invalid [[texture(...)]] slot attribute");
                        return T3D_ERR_METAL_SHADER;
                    }

                    const uint32_t slot = textureAttr->arg;
                    if (slot >= kMetalMaxTextureSlots)
                    {
                        logReflectError(stage, varName, textureAttr->line, textureAttr->col,
                            "Texture slot " + std::to_string(slot) + " exceeds limit " +
                            std::to_string(kMetalMaxTextureSlots));
                        return T3D_ERR_METAL_SHADER;
                    }
                    if (!usedTextureSlots.insert(slot).second)
                    {
                        logReflectError(stage, varName, textureAttr->line, textureAttr->col,
                            "Duplicate [[texture(" + std::to_string(slot) + ")]] binding");
                        return T3D_ERR_METAL_SHADER;
                    }

                    const bool writableTex = hasWritableTextureAccess(templateTokens);
                    if (writableTex && stage != SHADER_STAGE::kCompute)
                    {
                        logReflectError(stage, varName, varLine, varCol,
                            "Writable texture (access::write / access::read_write) is unsupported outside compute reflection");
                        return T3D_ERR_METAL_SHADER;
                    }

                    TEXTURE_TYPE texType = TEXTURE_TYPE::TT_2D;
                    bool isMultisample = false;
                    bool isDepth = false;
                    bool is1DArray = false;
                    if (!lookupTextureType(baseType, texType, isMultisample, isDepth, is1DArray))
                    {
                        logReflectError(stage, varName, varLine, varCol,
                            "Unsupported texture type '" + baseType + "'");
                        return T3D_ERR_METAL_SHADER;
                    }
                    if (!usedTextureNames.insert(varName).second)
                    {
                        logReflectError(stage, varName, varLine, varCol,
                            "Duplicate texture parameter name '" + varName + "'");
                        return T3D_ERR_METAL_SHADER;
                    }

                    uint32_t logicalSlot = slot;
                    bool unusedCounter = false;
                    if (writableTex)
                    {
                        if (!parseLogicalRegisterName(varName, 'u', logicalSlot, unusedCounter) || unusedCounter)
                        {
                            // 样例材质按 HLSL 资源名绑定 UAV；未使用 uN 时逻辑槽回退到 Metal 纹理下标
                            logicalSlot = slot;
                        }
                    }
                    else if (!parseLogicalRegisterName(varName, 't', logicalSlot, unusedCounter) || unusedCounter)
                    {
                        logicalSlot = slot;
                    }

                    MetalMSLTextureReflection texRef;
                    texRef.name = varName;
                    texRef.slot = slot;
                    texRef.logicalSlot = logicalSlot;
                    texRef.texType = texType;
                    texRef.isMultisample = isMultisample;
                    texRef.isDepth = isDepth;
                    texRef.is1DArray = is1DArray;
                    texRef.writable = writableTex;
                    texRef.readWrite = writableTex;
                    parsed.detail.textures.push_back(std::move(texRef));
                }
                else if (samplerAttr != nullptr)
                {
                    if (!samplerAttr->hasArg || !samplerAttr->argValid)
                    {
                        logReflectError(stage, varName, samplerAttr->line, samplerAttr->col,
                            "Invalid [[sampler(...)]] slot attribute");
                        return T3D_ERR_METAL_SHADER;
                    }

                    const uint32_t slot = samplerAttr->arg;
                    if (slot >= kMetalMaxSamplerSlots)
                    {
                        logReflectError(stage, varName, samplerAttr->line, samplerAttr->col,
                            "Sampler slot " + std::to_string(slot) + " exceeds limit " +
                            std::to_string(kMetalMaxSamplerSlots));
                        return T3D_ERR_METAL_SHADER;
                    }
                    if (!usedSamplerSlots.insert(slot).second)
                    {
                        logReflectError(stage, varName, samplerAttr->line, samplerAttr->col,
                            "Duplicate [[sampler(" + std::to_string(slot) + ")]] binding");
                        return T3D_ERR_METAL_SHADER;
                    }
                    if (stripMetalNamespace(baseType) != "sampler")
                    {
                        logReflectError(stage, varName, varLine, varCol,
                            "Expected 'sampler' type, got '" + baseType + "'");
                        return T3D_ERR_METAL_SHADER;
                    }
                    if (!usedRawSamplerNames.insert(varName).second)
                    {
                        logReflectError(stage, varName, varLine, varCol,
                            "Duplicate sampler parameter name '" + varName + "'");
                        return T3D_ERR_METAL_SHADER;
                    }

                    rawSamplers.push_back(RawSamplerDecl{varName, slot, varLine, varCol});
                }
            }

            if (!resolveSamplerPairings(stage, entry->name, entry->bodyTokens,
                parsed.detail.textures, rawSamplers, parsed.detail.samplers))
            {
                return T3D_ERR_METAL_SHADER;
            }

            std::unordered_set<uint32_t> logicalSRVBuffers;
            std::unordered_set<uint32_t> logicalSRVTextures;
            std::unordered_set<uint32_t> logicalUAVs;
            std::unordered_set<uint32_t> logicalCounters;
            for (const auto &dev : parsed.detail.deviceBuffers)
            {
                if (dev.isCounter)
                {
                    if (!logicalCounters.insert(dev.logicalSlot).second)
                    {
                        logReflectError(stage, entry->name, 1, 1,
                            "Duplicate counter mapping for u" + std::to_string(dev.logicalSlot));
                        return T3D_ERR_METAL_SHADER;
                    }
                    continue;
                }
                if (dev.writable)
                {
                    if (!logicalUAVs.insert(dev.logicalSlot).second)
                    {
                        logReflectError(stage, entry->name, 1, 1,
                            "Duplicate logical UAV slot u" + std::to_string(dev.logicalSlot));
                        return T3D_ERR_METAL_SHADER;
                    }
                }
                else if (!logicalSRVBuffers.insert(dev.logicalSlot).second)
                {
                    logReflectError(stage, entry->name, 1, 1,
                        "Duplicate logical SRV buffer slot t" + std::to_string(dev.logicalSlot));
                    return T3D_ERR_METAL_SHADER;
                }
            }
            for (const auto &tex : parsed.detail.textures)
            {
                if (tex.writable)
                {
                    if (!logicalUAVs.insert(tex.logicalSlot).second)
                    {
                        logReflectError(stage, entry->name, 1, 1,
                            "Duplicate logical UAV slot u" + std::to_string(tex.logicalSlot));
                        return T3D_ERR_METAL_SHADER;
                    }
                }
                else if (!logicalSRVTextures.insert(tex.logicalSlot).second)
                {
                    logReflectError(stage, entry->name, 1, 1,
                        "Duplicate logical SRV texture slot t" + std::to_string(tex.logicalSlot));
                    return T3D_ERR_METAL_SHADER;
                }
            }
            for (uint32_t counterSlot : logicalCounters)
            {
                if (logicalUAVs.find(counterSlot) == logicalUAVs.end())
                {
                    logReflectError(stage, entry->name, 1, 1,
                        "Counter u" + std::to_string(counterSlot) + "_counter has no matching UAV");
                    return T3D_ERR_METAL_SHADER;
                }
            }

            outResult = std::move(parsed);
            return T3D_OK;
        }
    }

    //--------------------------------------------------------------------------

    bool isValidMetalMSLUtf8(const char *source, size_t length)
    {
        if (source == nullptr || length == 0)
        {
            return false;
        }
        uint32_t errLine = 1;
        uint32_t errCol = 1;
        return validateUtf8(source, length, errLine, errCol);
    }

    //--------------------------------------------------------------------------

    TResult reflectMetalMSLDetail(
        const char *source,
        size_t length,
        SHADER_STAGE stage,
        MetalMSLReflectionDetail &outDetail)
    {
        ParsedMSLResult parsed;
        const TResult ret = parseMSLInternal(source, length, stage, parsed);
        if (T3D_FAILED(ret))
        {
            return ret;
        }
        outDetail = std::move(parsed.detail);
        return T3D_OK;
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
        ParsedMSLResult parsed;
        const TResult ret = parseMSLInternal(source, length, stage, parsed);
        if (T3D_FAILED(ret))
        {
            return ret;
        }

        // 先构建完整临时表，确保失败时不修改输出参数、不留半表
        ShaderConstantParams tmpConstants;
        for (const auto &rc : parsed.constants)
        {
            ShaderConstantParamPtr param = ShaderConstantParam::create(
                rc.cbufferName, rc.paramName, rc.bindingPoint, rc.size, rc.offset, rc.dataType);
            if (param == nullptr)
            {
                logReflectError(stage, rc.paramName, 1, 1, "Unable to allocate ShaderConstantParam");
                return T3D_ERR_METAL_SHADER;
            }
            tmpConstants.emplace(param->getName(), param);
        }

        ShaderSamplerParams tmpSamplers;
        for (const auto &tex : parsed.detail.textures)
        {
            if (tex.writable)
            {
                continue;
            }
            ShaderSamplerParamPtr param = ShaderSamplerParam::create(tex.name);
            if (param == nullptr)
            {
                logReflectError(stage, tex.name, 1, 1, "Unable to allocate ShaderSamplerParam for texture");
                return T3D_ERR_METAL_SHADER;
            }
            param->clearUsage();
            param->setTexBinding(tex.logicalSlot);
            param->setTextureType(tex.texType);
            param->setHasTexture(true);
            tmpSamplers.emplace(tex.name, param);
        }

        for (const auto &samp : parsed.detail.samplers)
        {
            ShaderSamplerParamPtr param;
            auto it = tmpSamplers.find(samp.pairedName);
            if (it == tmpSamplers.end())
            {
                param = ShaderSamplerParam::create(samp.pairedName);
                if (param == nullptr)
                {
                    logReflectError(stage, samp.pairedName, 1, 1, "Unable to allocate ShaderSamplerParam for sampler");
                    return T3D_ERR_METAL_SHADER;
                }
                param->clearUsage();
                tmpSamplers.emplace(samp.pairedName, param);
            }
            else
            {
                param = it->second;
            }
            param->setSamplerBinding(samp.slot);
            param->setHasSampler(true);
        }

        constantParams = std::move(tmpConstants);
        samplerParams = std::move(tmpSamplers);
        if (outEntryName != nullptr)
        {
            *outEntryName = parsed.detail.entryName;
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
        ParsedMSLResult parsed;
        const TResult ret = parseMSLInternal(source, length, stage, parsed);
        if (T3D_FAILED(ret))
        {
            // 失败时原样保留已有 samplerParams，不破坏材质状态
            return ret;
        }

        // 先在快照中计算每个已有项的新绑定，再一次性提交，仅重定位已有项、保留材质状态
        struct RelocEntry
        {
            ShaderSamplerParam *param {nullptr};
            bool                hasTex {false};
            uint32_t            texBinding {0};
            TEXTURE_TYPE        texType {TEXTURE_TYPE::TT_2D};
            bool                hasSamp {false};
            uint32_t            sampBinding {0};
        };

        std::unordered_map<String, RelocEntry> reloc;
        reloc.reserve(samplerParams.size());
        for (auto &item : samplerParams)
        {
            if (item.second != nullptr)
            {
                RelocEntry entry;
                entry.param = item.second.get();
                entry.texType = item.second->getTextureType();
                reloc.emplace(item.first, entry);
            }
        }

        for (const auto &tex : parsed.detail.textures)
        {
            auto it = reloc.find(tex.name);
            if (it != reloc.end())
            {
                it->second.hasTex = true;
                it->second.texBinding = tex.slot;
                it->second.texType = tex.texType;
            }
        }

        for (const auto &samp : parsed.detail.samplers)
        {
            auto it = reloc.find(samp.pairedName);
            if (it != reloc.end())
            {
                it->second.hasSamp = true;
                it->second.sampBinding = samp.slot;
            }
        }

        // 原子回写已有项（不新增、不删除 key）
        for (auto &kv : reloc)
        {
            RelocEntry &e = kv.second;
            e.param->clearUsage();
            if (e.hasTex)
            {
                e.param->setTexBinding(e.texBinding);
                e.param->setTextureType(e.texType);
                e.param->setHasTexture(true);
            }
            if (e.hasSamp)
            {
                e.param->setSamplerBinding(e.sampBinding);
                e.param->setHasSampler(true);
            }
        }

        if (outEntryName != nullptr)
        {
            *outEntryName = parsed.detail.entryName;
        }
        return T3D_OK;
    }
}
