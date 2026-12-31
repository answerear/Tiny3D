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

#include "Edit/EditorObjectSnapshot.h"
#include "Edit/EditorObjectAccess.h"

#include <algorithm>
#include <cstring>

namespace Tiny3D
{
    namespace Editor
    {
        namespace
        {
            constexpr uint32_t kMaxContainerElements = 1u << 20;
            constexpr uint32_t kMaxStructDepth = 16;

            //------------------------------------------------------------------
            // 轻量字节写入器（小端，带容量上限检查）
            //------------------------------------------------------------------
            class ByteWriter
            {
            public:
                explicit ByteWriter(TArray<uint8_t> &buf, size_t maxBytes)
                    : mBuf(buf), mMaxBytes(maxBytes) {}

                bool writeRaw(const void *data, size_t len)
                {
                    if (len == 0)
                    {
                        return true;
                    }
                    if (mBuf.size() + len > mMaxBytes)
                    {
                        return false;
                    }
                    const uint8_t *p = static_cast<const uint8_t *>(data);
                    mBuf.insert(mBuf.end(), p, p + len);
                    return true;
                }

                template <typename T>
                bool writePOD(const T &v)
                {
                    return writeRaw(&v, sizeof(T));
                }

                bool writeString(const String &s)
                {
                    const uint32_t len = static_cast<uint32_t>(s.size());
                    if (!writePOD(len))
                    {
                        return false;
                    }
                    return writeRaw(s.data(), len);
                }

                bool writeUUID(const UUID &id)
                {
                    return writeString(id.toString());
                }

            private:
                TArray<uint8_t> &mBuf;
                size_t mMaxBytes {kMaxEncodedValueBytes};
            };

            //------------------------------------------------------------------
            // 轻量字节读取器（带严格边界检查与无尾随字节检查）
            //------------------------------------------------------------------
            class ByteReader
            {
            public:
                explicit ByteReader(const TArray<uint8_t> &buf)
                    : mBuf(buf), mPos(0) {}

                bool readRaw(void *dst, size_t len)
                {
                    if (len > mBuf.size() - mPos)
                    {
                        return false;
                    }
                    if (len > 0)
                    {
                        std::memcpy(dst, mBuf.data() + mPos, len);
                        mPos += len;
                    }
                    return true;
                }

                template <typename T>
                bool readPOD(T &v)
                {
                    return readRaw(&v, sizeof(T));
                }

                bool readString(String &out)
                {
                    uint32_t len = 0;
                    if (!readPOD(len) || len > mBuf.size() - mPos)
                    {
                        return false;
                    }
                    out.assign(reinterpret_cast<const char *>(mBuf.data() + mPos), len);
                    mPos += len;
                    return true;
                }

                bool readUUID(UUID &out)
                {
                    String s;
                    if (!readString(s))
                    {
                        return false;
                    }
                    if (s.empty() || s == UUID::INVALID.toString())
                    {
                        out = UUID::INVALID;
                        return true;
                    }
                    out.fromString(s);
                    return true;
                }

                bool atEnd() const { return mPos == mBuf.size(); }

            private:
                const TArray<uint8_t> &mBuf;
                size_t mPos {0};
            };

            //------------------------------------------------------------------
            bool isForbiddenLiveObjectType(const RTTRType &rawType)
            {
                if (!rawType.is_valid())
                {
                    return true;
                }

                if (rawType.is_pointer() || rawType.is_wrapper())
                {
                    return true;
                }

                const RTTRType objType = RTTRType::get<Object>();
                if (objType.is_valid() && (rawType == objType || rawType.is_derived_from(objType)))
                {
                    return true;
                }

                return false;
            }

            //------------------------------------------------------------------
            TResult encodeVariantInternal(const RTTRVariant &value,
                ByteWriter &writer, EncodedValueKind &outKind, uint32_t depth);

            TResult decodeVariantInternal(ByteReader &reader, EncodedValueKind kind,
                const RTTRType &expectedType, RTTRVariant &out, uint32_t depth);

            //------------------------------------------------------------------
            TResult encodeVariantInternal(const RTTRVariant &value,
                ByteWriter &writer, EncodedValueKind &outKind, uint32_t depth)
            {
                if (!value.is_valid() || depth > kMaxStructDepth)
                {
                    return T3D_ERR_INVALID_PARAM;
                }

                const RTTRType t = value.get_type();
                if (isForbiddenLiveObjectType(t))
                {
                    return T3D_ERR_INVALID_PARAM;
                }

                if (t == RTTRType::get<bool>())
                {
                    outKind = EncodedValueKind::kBool;
                    const uint8_t b = value.get_value<bool>() ? 1 : 0;
                    return writer.writePOD(b) ? T3D_OK : T3D_ERR_OUT_OF_BOUND;
                }
                if (t == RTTRType::get<int8_t>())
                {
                    outKind = EncodedValueKind::kInt8;
                    const int8_t v = value.get_value<int8_t>();
                    return writer.writePOD(v) ? T3D_OK : T3D_ERR_OUT_OF_BOUND;
                }
                if (t == RTTRType::get<int16_t>())
                {
                    outKind = EncodedValueKind::kInt16;
                    const int16_t v = value.get_value<int16_t>();
                    return writer.writePOD(v) ? T3D_OK : T3D_ERR_OUT_OF_BOUND;
                }
                if (t == RTTRType::get<int32_t>())
                {
                    outKind = EncodedValueKind::kInt32;
                    const int32_t v = value.get_value<int32_t>();
                    return writer.writePOD(v) ? T3D_OK : T3D_ERR_OUT_OF_BOUND;
                }
                if (t == RTTRType::get<int64_t>())
                {
                    outKind = EncodedValueKind::kInt64;
                    const int64_t v = value.get_value<int64_t>();
                    return writer.writePOD(v) ? T3D_OK : T3D_ERR_OUT_OF_BOUND;
                }
                if (t == RTTRType::get<uint8_t>())
                {
                    outKind = EncodedValueKind::kUInt8;
                    const uint8_t v = value.get_value<uint8_t>();
                    return writer.writePOD(v) ? T3D_OK : T3D_ERR_OUT_OF_BOUND;
                }
                if (t == RTTRType::get<uint16_t>())
                {
                    outKind = EncodedValueKind::kUInt16;
                    const uint16_t v = value.get_value<uint16_t>();
                    return writer.writePOD(v) ? T3D_OK : T3D_ERR_OUT_OF_BOUND;
                }
                if (t == RTTRType::get<uint32_t>())
                {
                    outKind = EncodedValueKind::kUInt32;
                    const uint32_t v = value.get_value<uint32_t>();
                    return writer.writePOD(v) ? T3D_OK : T3D_ERR_OUT_OF_BOUND;
                }
                if (t == RTTRType::get<uint64_t>())
                {
                    outKind = EncodedValueKind::kUInt64;
                    const uint64_t v = value.get_value<uint64_t>();
                    return writer.writePOD(v) ? T3D_OK : T3D_ERR_OUT_OF_BOUND;
                }
                if (t == RTTRType::get<float>())
                {
                    outKind = EncodedValueKind::kFloat;
                    const float v = value.get_value<float>();
                    return writer.writePOD(v) ? T3D_OK : T3D_ERR_OUT_OF_BOUND;
                }
                if (t == RTTRType::get<double>())
                {
                    outKind = EncodedValueKind::kDouble;
                    const double v = value.get_value<double>();
                    return writer.writePOD(v) ? T3D_OK : T3D_ERR_OUT_OF_BOUND;
                }
                if (t == RTTRType::get<String>())
                {
                    outKind = EncodedValueKind::kString;
                    return writer.writeString(value.get_value<String>()) ? T3D_OK : T3D_ERR_OUT_OF_BOUND;
                }
                if (t == RTTRType::get<UUID>())
                {
                    outKind = EncodedValueKind::kUUID;
                    return writer.writeUUID(value.get_value<UUID>()) ? T3D_OK : T3D_ERR_OUT_OF_BOUND;
                }
                if (t == RTTRType::get<Vector2>())
                {
                    outKind = EncodedValueKind::kVector2;
                    const Vector2 &v = value.get_value<Vector2>();
                    const Real arr[2] = {v.x(), v.y()};
                    return writer.writeRaw(arr, sizeof(arr)) ? T3D_OK : T3D_ERR_OUT_OF_BOUND;
                }
                if (t == RTTRType::get<Vector3>())
                {
                    outKind = EncodedValueKind::kVector3;
                    const Vector3 &v = value.get_value<Vector3>();
                    const Real arr[3] = {v.x(), v.y(), v.z()};
                    return writer.writeRaw(arr, sizeof(arr)) ? T3D_OK : T3D_ERR_OUT_OF_BOUND;
                }
                if (t == RTTRType::get<Vector4>())
                {
                    outKind = EncodedValueKind::kVector4;
                    const Vector4 &v = value.get_value<Vector4>();
                    const Real arr[4] = {v.x(), v.y(), v.z(), v.w()};
                    return writer.writeRaw(arr, sizeof(arr)) ? T3D_OK : T3D_ERR_OUT_OF_BOUND;
                }
                if (t == RTTRType::get<Quaternion>())
                {
                    outKind = EncodedValueKind::kQuaternion;
                    const Quaternion &q = value.get_value<Quaternion>();
                    const Real arr[4] = {q.w(), q.x(), q.y(), q.z()};
                    return writer.writeRaw(arr, sizeof(arr)) ? T3D_OK : T3D_ERR_OUT_OF_BOUND;
                }
                if (t == RTTRType::get<ColorRGB>())
                {
                    outKind = EncodedValueKind::kColorRGB;
                    const ColorRGB &c = value.get_value<ColorRGB>();
                    const Real arr[3] = {c.red(), c.green(), c.blue()};
                    return writer.writeRaw(arr, sizeof(arr)) ? T3D_OK : T3D_ERR_OUT_OF_BOUND;
                }
                if (t == RTTRType::get<ColorRGBA>())
                {
                    outKind = EncodedValueKind::kColorRGBA;
                    const ColorRGBA &c = value.get_value<ColorRGBA>();
                    const Real arr[4] = {c.red(), c.green(), c.blue(), c.alpha()};
                    return writer.writeRaw(arr, sizeof(arr)) ? T3D_OK : T3D_ERR_OUT_OF_BOUND;
                }
                if (t == RTTRType::get<Color4>())
                {
                    outKind = EncodedValueKind::kColor4;
                    const Color4 &c = value.get_value<Color4>();
                    const uint32_t v = c.A8R8G8B8();
                    return writer.writePOD(v) ? T3D_OK : T3D_ERR_OUT_OF_BOUND;
                }
                if (t == RTTRType::get<Radian>())
                {
                    outKind = EncodedValueKind::kRadian;
                    const Real v = value.get_value<Radian>().valueRadians();
                    return writer.writePOD(v) ? T3D_OK : T3D_ERR_OUT_OF_BOUND;
                }
                if (t == RTTRType::get<Degree>())
                {
                    outKind = EncodedValueKind::kDegree;
                    const Real v = value.get_value<Degree>().valueDegrees();
                    return writer.writePOD(v) ? T3D_OK : T3D_ERR_OUT_OF_BOUND;
                }
                if (t == RTTRType::get<Matrix3>())
                {
                    outKind = EncodedValueKind::kMatrix3;
                    const Matrix3 &m = value.get_value<Matrix3>();
                    Real arr[9];
                    for (size_t r = 0; r < 3; ++r)
                    {
                        for (size_t c = 0; c < 3; ++c)
                        {
                            arr[r * 3 + c] = m[r][c];
                        }
                    }
                    return writer.writeRaw(arr, sizeof(arr)) ? T3D_OK : T3D_ERR_OUT_OF_BOUND;
                }
                if (t == RTTRType::get<Matrix4>())
                {
                    outKind = EncodedValueKind::kMatrix4;
                    const Matrix4 &m = value.get_value<Matrix4>();
                    Real arr[16];
                    for (size_t r = 0; r < 4; ++r)
                    {
                        for (size_t c = 0; c < 4; ++c)
                        {
                            arr[r * 4 + c] = m[r][c];
                        }
                    }
                    return writer.writeRaw(arr, sizeof(arr)) ? T3D_OK : T3D_ERR_OUT_OF_BOUND;
                }
                if (t.is_enumeration())
                {
                    outKind = EncodedValueKind::kEnum;
                    const rttr::enumeration en = t.get_enumeration();
                    const String enumName = en.value_to_name(value).to_string();
                    bool ok = false;
                    const int64_t rawVal = value.to_int64(&ok);
                    if (!ok)
                    {
                        return T3D_ERR_INVALID_PARAM;
                    }
                    if (!writer.writeString(enumName) || !writer.writePOD(rawVal))
                    {
                        return T3D_ERR_OUT_OF_BOUND;
                    }
                    return T3D_OK;
                }
                if (value.is_sequential_container())
                {
                    outKind = EncodedValueKind::kSequential;
                    const auto view = value.create_sequential_view();
                    const size_t count = view.get_size();
                    if (count > kMaxContainerElements)
                    {
                        return T3D_ERR_OUT_OF_BOUND;
                    }
                    const uint32_t uCount = static_cast<uint32_t>(count);
                    if (!writer.writePOD(uCount))
                    {
                        return T3D_ERR_OUT_OF_BOUND;
                    }

                    for (size_t i = 0; i < count; ++i)
                    {
                        RTTRVariant elem = view.get_value(i);
                        if (elem.get_type().is_wrapper())
                        {
                            elem = elem.extract_wrapped_value();
                        }
                        if (isForbiddenLiveObjectType(elem.get_type()))
                        {
                            return T3D_ERR_INVALID_PARAM;
                        }
                        TArray<uint8_t> elemBytes;
                        ByteWriter elemWriter(elemBytes, kMaxEncodedValueBytes);
                        EncodedValueKind elemKind = EncodedValueKind::kInvalid;
                        TResult ret = encodeVariantInternal(elem, elemWriter, elemKind, depth + 1);
                        if (T3D_FAILED(ret))
                        {
                            return ret;
                        }
                        const uint8_t kindByte = static_cast<uint8_t>(elemKind);
                        const uint32_t byteLen = static_cast<uint32_t>(elemBytes.size());
                        if (!writer.writePOD(kindByte)
                            || !writer.writeString(elem.get_type().get_name().to_string())
                            || !writer.writePOD(byteLen)
                            || !writer.writeRaw(elemBytes.data(), byteLen))
                        {
                            return T3D_ERR_OUT_OF_BOUND;
                        }
                    }
                    return T3D_OK;
                }

                // 通用可反射值结构体（非 Object 派生）
                auto props = t.get_properties();
                if (!props.empty())
                {
                    outKind = EncodedValueKind::kStruct;
                    TArray<rttr::property> serializableProps;
                    for (const auto &p : props)
                    {
                        if (p.is_readonly() || p.get_metadata("NO_SERIALIZE").is_valid())
                        {
                            continue;
                        }
                        serializableProps.push_back(p);
                    }
                    std::sort(serializableProps.begin(), serializableProps.end(),
                        [](const rttr::property &a, const rttr::property &b)
                        {
                            return a.get_name().to_string() < b.get_name().to_string();
                        });

                    const uint32_t propCount = static_cast<uint32_t>(serializableProps.size());
                    if (!writer.writePOD(propCount))
                    {
                        return T3D_ERR_OUT_OF_BOUND;
                    }

                    RTTRObject inst(value);
                    for (const auto &p : serializableProps)
                    {
                        RTTRVariant pv = p.get_value(inst);
                        if (!pv.is_valid())
                        {
                            return T3D_ERR_INVALID_PARAM;
                        }
                        TArray<uint8_t> fieldBytes;
                        ByteWriter fieldWriter(fieldBytes, kMaxEncodedValueBytes);
                        EncodedValueKind fieldKind = EncodedValueKind::kInvalid;
                        TResult ret = encodeVariantInternal(pv, fieldWriter, fieldKind, depth + 1);
                        if (T3D_FAILED(ret))
                        {
                            return ret;
                        }
                        const uint8_t kindByte = static_cast<uint8_t>(fieldKind);
                        const uint32_t byteLen = static_cast<uint32_t>(fieldBytes.size());
                        if (!writer.writeString(p.get_name().to_string())
                            || !writer.writePOD(kindByte)
                            || !writer.writeString(pv.get_type().get_name().to_string())
                            || !writer.writePOD(byteLen)
                            || !writer.writeRaw(fieldBytes.data(), byteLen))
                        {
                            return T3D_ERR_OUT_OF_BOUND;
                        }
                    }
                    return T3D_OK;
                }

                return T3D_ERR_INVALID_PARAM;
            }

            //------------------------------------------------------------------
            TResult decodeVariantInternal(ByteReader &reader, EncodedValueKind kind,
                const RTTRType &expectedType, RTTRVariant &out, uint32_t depth)
            {
                if (!expectedType.is_valid() || depth > kMaxStructDepth)
                {
                    return T3D_ERR_INVALID_PARAM;
                }
                if (isForbiddenLiveObjectType(expectedType))
                {
                    return T3D_ERR_INVALID_PARAM;
                }

                switch (kind)
                {
                case EncodedValueKind::kBool:
                {
                    if (expectedType != RTTRType::get<bool>()) return T3D_ERR_INVALID_PARAM;
                    uint8_t b = 0;
                    if (!reader.readPOD(b) || (b != 0 && b != 1)) return T3D_ERR_INVALID_PARAM;
                    out = (b != 0);
                    return T3D_OK;
                }
                case EncodedValueKind::kInt8:
                {
                    if (expectedType != RTTRType::get<int8_t>()) return T3D_ERR_INVALID_PARAM;
                    int8_t v = 0;
                    if (!reader.readPOD(v)) return T3D_ERR_INVALID_PARAM;
                    out = v;
                    return T3D_OK;
                }
                case EncodedValueKind::kInt16:
                {
                    if (expectedType != RTTRType::get<int16_t>()) return T3D_ERR_INVALID_PARAM;
                    int16_t v = 0;
                    if (!reader.readPOD(v)) return T3D_ERR_INVALID_PARAM;
                    out = v;
                    return T3D_OK;
                }
                case EncodedValueKind::kInt32:
                {
                    if (expectedType != RTTRType::get<int32_t>()) return T3D_ERR_INVALID_PARAM;
                    int32_t v = 0;
                    if (!reader.readPOD(v)) return T3D_ERR_INVALID_PARAM;
                    out = v;
                    return T3D_OK;
                }
                case EncodedValueKind::kInt64:
                {
                    if (expectedType != RTTRType::get<int64_t>()) return T3D_ERR_INVALID_PARAM;
                    int64_t v = 0;
                    if (!reader.readPOD(v)) return T3D_ERR_INVALID_PARAM;
                    out = v;
                    return T3D_OK;
                }
                case EncodedValueKind::kUInt8:
                {
                    if (expectedType != RTTRType::get<uint8_t>()) return T3D_ERR_INVALID_PARAM;
                    uint8_t v = 0;
                    if (!reader.readPOD(v)) return T3D_ERR_INVALID_PARAM;
                    out = v;
                    return T3D_OK;
                }
                case EncodedValueKind::kUInt16:
                {
                    if (expectedType != RTTRType::get<uint16_t>()) return T3D_ERR_INVALID_PARAM;
                    uint16_t v = 0;
                    if (!reader.readPOD(v)) return T3D_ERR_INVALID_PARAM;
                    out = v;
                    return T3D_OK;
                }
                case EncodedValueKind::kUInt32:
                {
                    if (expectedType != RTTRType::get<uint32_t>()) return T3D_ERR_INVALID_PARAM;
                    uint32_t v = 0;
                    if (!reader.readPOD(v)) return T3D_ERR_INVALID_PARAM;
                    out = v;
                    return T3D_OK;
                }
                case EncodedValueKind::kUInt64:
                {
                    if (expectedType != RTTRType::get<uint64_t>()) return T3D_ERR_INVALID_PARAM;
                    uint64_t v = 0;
                    if (!reader.readPOD(v)) return T3D_ERR_INVALID_PARAM;
                    out = v;
                    return T3D_OK;
                }
                case EncodedValueKind::kFloat:
                {
                    if (expectedType != RTTRType::get<float>()) return T3D_ERR_INVALID_PARAM;
                    float v = 0.0f;
                    if (!reader.readPOD(v)) return T3D_ERR_INVALID_PARAM;
                    out = v;
                    return T3D_OK;
                }
                case EncodedValueKind::kDouble:
                {
                    if (expectedType != RTTRType::get<double>()) return T3D_ERR_INVALID_PARAM;
                    double v = 0.0;
                    if (!reader.readPOD(v)) return T3D_ERR_INVALID_PARAM;
                    out = v;
                    return T3D_OK;
                }
                case EncodedValueKind::kString:
                {
                    if (expectedType != RTTRType::get<String>()) return T3D_ERR_INVALID_PARAM;
                    String s;
                    if (!reader.readString(s)) return T3D_ERR_INVALID_PARAM;
                    out = s;
                    return T3D_OK;
                }
                case EncodedValueKind::kUUID:
                {
                    if (expectedType != RTTRType::get<UUID>()) return T3D_ERR_INVALID_PARAM;
                    UUID id = UUID::INVALID;
                    if (!reader.readUUID(id)) return T3D_ERR_INVALID_PARAM;
                    out = id;
                    return T3D_OK;
                }
                case EncodedValueKind::kVector2:
                {
                    if (expectedType != RTTRType::get<Vector2>()) return T3D_ERR_INVALID_PARAM;
                    Real arr[2] = {};
                    if (!reader.readRaw(arr, sizeof(arr))) return T3D_ERR_INVALID_PARAM;
                    out = Vector2(arr[0], arr[1]);
                    return T3D_OK;
                }
                case EncodedValueKind::kVector3:
                {
                    if (expectedType != RTTRType::get<Vector3>()) return T3D_ERR_INVALID_PARAM;
                    Real arr[3] = {};
                    if (!reader.readRaw(arr, sizeof(arr))) return T3D_ERR_INVALID_PARAM;
                    out = Vector3(arr[0], arr[1], arr[2]);
                    return T3D_OK;
                }
                case EncodedValueKind::kVector4:
                {
                    if (expectedType != RTTRType::get<Vector4>()) return T3D_ERR_INVALID_PARAM;
                    Real arr[4] = {};
                    if (!reader.readRaw(arr, sizeof(arr))) return T3D_ERR_INVALID_PARAM;
                    out = Vector4(arr[0], arr[1], arr[2], arr[3]);
                    return T3D_OK;
                }
                case EncodedValueKind::kQuaternion:
                {
                    if (expectedType != RTTRType::get<Quaternion>()) return T3D_ERR_INVALID_PARAM;
                    Real arr[4] = {};
                    if (!reader.readRaw(arr, sizeof(arr))) return T3D_ERR_INVALID_PARAM;
                    out = Quaternion(arr[0], arr[1], arr[2], arr[3]);
                    return T3D_OK;
                }
                case EncodedValueKind::kColorRGB:
                {
                    if (expectedType != RTTRType::get<ColorRGB>()) return T3D_ERR_INVALID_PARAM;
                    Real arr[3] = {};
                    if (!reader.readRaw(arr, sizeof(arr))) return T3D_ERR_INVALID_PARAM;
                    out = ColorRGB(arr[0], arr[1], arr[2]);
                    return T3D_OK;
                }
                case EncodedValueKind::kColorRGBA:
                {
                    if (expectedType != RTTRType::get<ColorRGBA>()) return T3D_ERR_INVALID_PARAM;
                    Real arr[4] = {};
                    if (!reader.readRaw(arr, sizeof(arr))) return T3D_ERR_INVALID_PARAM;
                    out = ColorRGBA(arr[0], arr[1], arr[2], arr[3]);
                    return T3D_OK;
                }
                case EncodedValueKind::kColor4:
                {
                    if (expectedType != RTTRType::get<Color4>()) return T3D_ERR_INVALID_PARAM;
                    uint32_t v = 0;
                    if (!reader.readPOD(v)) return T3D_ERR_INVALID_PARAM;
                    const uint8_t a = static_cast<uint8_t>((v >> 24) & 0xFF);
                    const uint8_t r = static_cast<uint8_t>((v >> 16) & 0xFF);
                    const uint8_t g = static_cast<uint8_t>((v >> 8) & 0xFF);
                    const uint8_t b = static_cast<uint8_t>(v & 0xFF);
                    out = Color4(r, g, b, a);
                    return T3D_OK;
                }
                case EncodedValueKind::kRadian:
                {
                    if (expectedType != RTTRType::get<Radian>()) return T3D_ERR_INVALID_PARAM;
                    Real v = 0;
                    if (!reader.readPOD(v)) return T3D_ERR_INVALID_PARAM;
                    out = Radian(v);
                    return T3D_OK;
                }
                case EncodedValueKind::kDegree:
                {
                    if (expectedType != RTTRType::get<Degree>()) return T3D_ERR_INVALID_PARAM;
                    Real v = 0;
                    if (!reader.readPOD(v)) return T3D_ERR_INVALID_PARAM;
                    out = Degree(v);
                    return T3D_OK;
                }
                case EncodedValueKind::kMatrix3:
                {
                    if (expectedType != RTTRType::get<Matrix3>()) return T3D_ERR_INVALID_PARAM;
                    Real arr[9] = {};
                    if (!reader.readRaw(arr, sizeof(arr))) return T3D_ERR_INVALID_PARAM;
                    Matrix3 m;
                    for (size_t r = 0; r < 3; ++r)
                    {
                        for (size_t c = 0; c < 3; ++c)
                        {
                            m[r][c] = arr[r * 3 + c];
                        }
                    }
                    out = m;
                    return T3D_OK;
                }
                case EncodedValueKind::kMatrix4:
                {
                    if (expectedType != RTTRType::get<Matrix4>()) return T3D_ERR_INVALID_PARAM;
                    Real arr[16] = {};
                    if (!reader.readRaw(arr, sizeof(arr))) return T3D_ERR_INVALID_PARAM;
                    Matrix4 m;
                    for (size_t r = 0; r < 4; ++r)
                    {
                        for (size_t c = 0; c < 4; ++c)
                        {
                            m[r][c] = arr[r * 4 + c];
                        }
                    }
                    out = m;
                    return T3D_OK;
                }
                case EncodedValueKind::kEnum:
                {
                    if (!expectedType.is_enumeration()) return T3D_ERR_INVALID_PARAM;
                    String enumName;
                    int64_t rawVal = 0;
                    if (!reader.readString(enumName) || !reader.readPOD(rawVal))
                    {
                        return T3D_ERR_INVALID_PARAM;
                    }
                    const rttr::enumeration en = expectedType.get_enumeration();
                    if (!enumName.empty())
                    {
                        RTTRVariant byName = en.name_to_value(enumName);
                        if (byName.is_valid())
                        {
                            out = byName;
                            return T3D_OK;
                        }
                    }
                    // 允许位掩码类枚举按底层整数还原
                    RTTRVariant v(rawVal);
                    if (!v.convert(expectedType))
                    {
                        return T3D_ERR_INVALID_PARAM;
                    }
                    out = v;
                    return T3D_OK;
                }
                case EncodedValueKind::kSequential:
                {
                    if (!expectedType.is_sequential_container()) return T3D_ERR_INVALID_PARAM;
                    uint32_t count = 0;
                    if (!reader.readPOD(count) || count > kMaxContainerElements)
                    {
                        return T3D_ERR_INVALID_PARAM;
                    }

                    RTTRVariant container = expectedType.create();
                    if (!container.is_valid())
                    {
                        return T3D_ERR_INVALID_PARAM;
                    }
                    auto view = container.create_sequential_view();
                    const RTTRType elemExpectedType = view.get_value_type();
                    if (view.is_dynamic())
                    {
                        view.set_size(count);
                    }
                    else if (view.get_size() != count)
                    {
                        return T3D_ERR_INVALID_PARAM;
                    }

                    for (uint32_t i = 0; i < count; ++i)
                    {
                        uint8_t kindByte = 0;
                        String elemTypeName;
                        uint32_t byteLen = 0;
                        if (!reader.readPOD(kindByte)
                            || !reader.readString(elemTypeName)
                            || !reader.readPOD(byteLen)
                            || byteLen > kMaxEncodedValueBytes)
                        {
                            return T3D_ERR_INVALID_PARAM;
                        }

                        TArray<uint8_t> elemBytes(byteLen);
                        if (byteLen > 0 && !reader.readRaw(elemBytes.data(), byteLen))
                        {
                            return T3D_ERR_INVALID_PARAM;
                        }

                        ByteReader elemReader(elemBytes);
                        RTTRVariant elemVal;
                        TResult ret = decodeVariantInternal(elemReader,
                            static_cast<EncodedValueKind>(kindByte),
                            elemExpectedType, elemVal, depth + 1);
                        if (T3D_FAILED(ret) || !elemReader.atEnd())
                        {
                            return T3D_ERR_INVALID_PARAM;
                        }
                        if (!view.set_value(i, elemVal))
                        {
                            return T3D_ERR_INVALID_PARAM;
                        }
                    }

                    out = container;
                    return T3D_OK;
                }
                case EncodedValueKind::kStruct:
                {
                    uint32_t propCount = 0;
                    if (!reader.readPOD(propCount) || propCount > kMaxContainerElements)
                    {
                        return T3D_ERR_INVALID_PARAM;
                    }

                    RTTRVariant structVal = expectedType.create();
                    if (!structVal.is_valid())
                    {
                        return T3D_ERR_INVALID_PARAM;
                    }
                    RTTRObject inst(structVal);

                    for (uint32_t i = 0; i < propCount; ++i)
                    {
                        String propName;
                        uint8_t kindByte = 0;
                        String fieldTypeName;
                        uint32_t byteLen = 0;
                        if (!reader.readString(propName)
                            || !reader.readPOD(kindByte)
                            || !reader.readString(fieldTypeName)
                            || !reader.readPOD(byteLen)
                            || byteLen > kMaxEncodedValueBytes)
                        {
                            return T3D_ERR_INVALID_PARAM;
                        }

                        TArray<uint8_t> fieldBytes(byteLen);
                        if (byteLen > 0 && !reader.readRaw(fieldBytes.data(), byteLen))
                        {
                            return T3D_ERR_INVALID_PARAM;
                        }

                        const rttr::property prop = expectedType.get_property(propName);
                        if (!prop.is_valid() || prop.is_readonly())
                        {
                            return T3D_ERR_INVALID_PARAM;
                        }

                        ByteReader fieldReader(fieldBytes);
                        RTTRVariant fieldVal;
                        TResult ret = decodeVariantInternal(fieldReader,
                            static_cast<EncodedValueKind>(kindByte),
                            prop.get_type(), fieldVal, depth + 1);
                        if (T3D_FAILED(ret) || !fieldReader.atEnd())
                        {
                            return T3D_ERR_INVALID_PARAM;
                        }
                        if (!prop.set_value(inst, fieldVal))
                        {
                            return T3D_ERR_INVALID_PARAM;
                        }
                    }

                    out = structVal;
                    return T3D_OK;
                }
                default:
                    return T3D_ERR_INVALID_PARAM;
                }
            }

            //------------------------------------------------------------------
            bool isAncestorInSet(Scene &scene, const UUID &candidate,
                const std::unordered_set<UUID, UUIDHash, UUIDEqual> &selectedSet)
            {
                GameObject *obj = nullptr;
                if (T3D_FAILED(EditorObjectAccess::resolveGameObject(scene, candidate, obj)) || obj == nullptr)
                {
                    return false;
                }

                TransformNode *node = obj->getTransformNode();
                if (node == nullptr)
                {
                    return false;
                }

                TransformNode *parent = node->getParent();
                while (parent != nullptr)
                {
                    GameObject *parentOwner = parent->getGameObject();
                    if (parentOwner != nullptr
                        && selectedSet.find(parentOwner->getUUID()) != selectedSet.end())
                    {
                        return true;
                    }
                    parent = parent->getParent();
                }
                return false;
            }

            //------------------------------------------------------------------
            void collectUUIDsFromEncodedValue(const EncodedValue &val, TArray<UUID> &outUUIDs)
            {
                if (!val.isValid())
                {
                    return;
                }

                if (val.kind == EncodedValueKind::kUUID)
                {
                    RTTRVariant v;
                    if (T3D_SUCCEEDED(EditorObjectSnapshot::decodeVariant(val, RTTRType::get<UUID>(), v)))
                    {
                        const UUID id = v.get_value<UUID>();
                        if (id != UUID::INVALID)
                        {
                            outUUIDs.push_back(id);
                        }
                    }
                }
                else if (val.kind == EncodedValueKind::kSequential)
                {
                    RTTRVariant v;
                    if (T3D_SUCCEEDED(EditorObjectSnapshot::decodeVariant(val, RTTRType::get<TArray<UUID>>(), v)))
                    {
                        const auto &arr = v.get_value<TArray<UUID>>();
                        for (const UUID &id : arr)
                        {
                            if (id != UUID::INVALID)
                            {
                                outUUIDs.push_back(id);
                            }
                        }
                    }
                }
            }
        } // anonymous namespace

        //----------------------------------------------------------------------
        // PropertyBag
        //----------------------------------------------------------------------

        const PropertyEntry *PropertyBag::find(const String &path) const
        {
            for (const auto &e : entries)
            {
                if (e.path == path)
                {
                    return &e;
                }
            }
            return nullptr;
        }

        //----------------------------------------------------------------------

        PropertyEntry *PropertyBag::find(const String &path)
        {
            for (auto &e : entries)
            {
                if (e.path == path)
                {
                    return &e;
                }
            }
            return nullptr;
        }

        //----------------------------------------------------------------------

        void PropertyBag::setOrInsert(const String &path, const EncodedValue &value)
        {
            if (PropertyEntry *existing = find(path))
            {
                existing->value = value;
                return;
            }
            PropertyEntry entry;
            entry.path = path;
            entry.value = value;
            entries.push_back(std::move(entry));
        }

        //----------------------------------------------------------------------

        void PropertyBag::sortDeterministic()
        {
            std::sort(entries.begin(), entries.end(),
                [](const PropertyEntry &a, const PropertyEntry &b)
                {
                    return a.path < b.path;
                });
        }

        //----------------------------------------------------------------------

        PropertyBag PropertyBag::diff(const PropertyBag &before, const PropertyBag &after)
        {
            PropertyBag result;
            for (const auto &afterEntry : after.entries)
            {
                const PropertyEntry *beforeEntry = before.find(afterEntry.path);
                if (beforeEntry == nullptr || beforeEntry->value != afterEntry.value)
                {
                    result.entries.push_back(afterEntry);
                }
            }
            result.sortDeterministic();
            return result;
        }

        //----------------------------------------------------------------------

        size_t PropertyBag::memoryFootprint() const
        {
            size_t total = sizeof(*this);
            for (const auto &e : entries)
            {
                total += e.memoryFootprint();
            }
            return total;
        }

        //----------------------------------------------------------------------

        size_t ComponentRecord::memoryFootprint() const
        {
            return sizeof(*this)
                + typeName.capacity()
                + fallbackSlotKey.capacity()
                + properties.memoryFootprint();
        }

        //----------------------------------------------------------------------

        size_t NodeRecord::memoryFootprint() const
        {
            size_t total = sizeof(*this) + name.capacity() + childIds.capacity() * sizeof(UUID);
            for (const auto &comp : components)
            {
                total += comp.memoryFootprint();
            }
            return total;
        }

        //----------------------------------------------------------------------

        const NodeRecord *ObjectGraphSnapshot::findNode(const UUID &nodeId) const
        {
            for (const auto &node : nodes)
            {
                if (node.nodeId == nodeId)
                {
                    return &node;
                }
            }
            return nullptr;
        }

        //----------------------------------------------------------------------

        size_t ObjectGraphSnapshot::memoryFootprint() const
        {
            size_t total = sizeof(*this)
                + roots.capacity() * sizeof(GraphPlacement);
            for (const auto &n : nodes)
            {
                total += n.memoryFootprint();
            }
            for (const auto &e : externalRefs)
            {
                total += e.memoryFootprint();
            }
            return total;
        }

        //----------------------------------------------------------------------
        // EditorObjectSnapshot
        //----------------------------------------------------------------------

        RefSemantics EditorObjectSnapshot::classifyPropertyRefSemantics(
            const RTTRType &ownerType, const String &propName, const rttr::property &prop)
        {
            // 1. 优先读取 RTTR 显式元数据标注
            if (prop.is_valid())
            {
                const RTTRVariant meta = prop.get_metadata("RefSemantics");
                if (meta.is_valid() && meta.is_type<String>())
                {
                    const String s = meta.get_value<String>();
                    if (s == "GameObject") return RefSemantics::kGameObjectRef;
                    if (s == "Component") return RefSemantics::kComponentRef;
                    if (s == "Asset") return RefSemantics::kAssetRef;
                    if (s == "PrefabTemplate") return RefSemantics::kPrefabTemplateKey;
                    if (s == "PlainUUID") return RefSemantics::kPlainUUID;
                }
                else if (meta.is_valid() && meta.can_convert<String>())
                {
                    const String s = meta.to_string();
                    if (s == "GameObject") return RefSemantics::kGameObjectRef;
                    if (s == "Component") return RefSemantics::kComponentRef;
                    if (s == "Asset") return RefSemantics::kAssetRef;
                    if (s == "PrefabTemplate") return RefSemantics::kPrefabTemplateKey;
                    if (s == "PlainUUID") return RefSemantics::kPlainUUID;
                }

                if (prop.get_metadata("ASSET_REF").is_valid())
                {
                    return RefSemantics::kAssetRef;
                }
            }

            // 2. 引擎内置组件与 PrefabInstance 的显式引用语义表
            const String ownerName = ownerType.is_valid() ? ownerType.get_name().to_string() : String();
            if (ownerName == "Geometry" || ownerType == RTTRType::get<Geometry>())
            {
                if (propName == "MeshUUID")
                {
                    return RefSemantics::kAssetRef;
                }
            }
            if (ownerName == "Skybox" || ownerType == RTTRType::get<Skybox>())
            {
                if (propName == "MaterialUUID")
                {
                    return RefSemantics::kAssetRef;
                }
            }
            if (ownerName == "PrefabInstance" || ownerType == RTTRType::get<PrefabInstance>())
            {
                if (propName == "SourcePrefabUUID")
                {
                    return RefSemantics::kAssetRef;
                }
                if (propName == "MappedTemplateUUIDs" || propName == "Modifications")
                {
                    return RefSemantics::kPrefabTemplateKey;
                }
                if (propName == "MappedInstanceUUIDs")
                {
                    return RefSemantics::kGameObjectRef;
                }
            }

            // 3. 未显式声明对象引用语义的 UUID 默认为 kPlainUUID，禁止盲扫重写
            if (prop.is_valid())
            {
                const RTTRType pt = prop.get_type();
                if (pt == RTTRType::get<UUID>() || pt == RTTRType::get<TArray<UUID>>())
                {
                    return RefSemantics::kPlainUUID;
                }
            }

            return RefSemantics::kPlainValue;
        }

        //----------------------------------------------------------------------

        bool EditorObjectSnapshot::shouldSkipProperty(const RTTRType &ownerType,
            const rttr::property &prop, PropertyScope scope)
        {
            if (!prop.is_valid())
            {
                return true;
            }

            if (prop.is_readonly())
            {
                return true;
            }

            if (prop.get_metadata("NO_SERIALIZE").is_valid())
            {
                return true;
            }

            const RTTRType pt = prop.get_type();
            if (isForbiddenLiveObjectType(pt))
            {
                return true;
            }

            const String name = prop.get_name().to_string();
            // 结构与身份字段由专门的 Record / 拓扑操作管理，不进入 PropertyBag
            if (name == "UUID" || name == "Components" || name == "Children"
                || name == "Parent" || name == "GameObjects")
            {
                return true;
            }

            if (scope == PropertyScope::kResettableOnly)
            {
                if (name == "Enabled" && ownerType.is_derived_from(RTTRType::get<Component>()))
                {
                    // 组件启用态归属组件头开关，ResetComponent 只重置组件自身属性
                    return true;
                }
            }

            return false;
        }

        //----------------------------------------------------------------------

        TResult EditorObjectSnapshot::encodeVariant(const RTTRVariant &value,
            RefSemantics semantics, EncodedValue &out, size_t maxBytes)
        {
            out = EncodedValue{};
            if (!value.is_valid())
            {
                return T3D_ERR_INVALID_PARAM;
            }

            const RTTRType t = value.get_type();
            if (isForbiddenLiveObjectType(t))
            {
                return T3D_ERR_INVALID_PARAM;
            }

            TArray<uint8_t> bytes;
            ByteWriter writer(bytes, maxBytes);
            EncodedValueKind kind = EncodedValueKind::kInvalid;
            TResult ret = encodeVariantInternal(value, writer, kind, 0);
            if (T3D_FAILED(ret))
            {
                return ret;
            }

            out.formatVersion = kEncodedValueFormatVersion;
            out.kind = kind;
            out.typeName = t.get_name().to_string();
            out.refSemantics = semantics;
            out.bytes = std::move(bytes);
            return T3D_OK;
        }

        //----------------------------------------------------------------------

        TResult EditorObjectSnapshot::decodeVariant(const EncodedValue &encoded,
            const RTTRType &expectedType, RTTRVariant &out)
        {
            out = RTTRVariant();
            if (!encoded.isValid() || !expectedType.is_valid())
            {
                return T3D_ERR_INVALID_PARAM;
            }
            if (encoded.formatVersion != kEncodedValueFormatVersion)
            {
                return T3D_ERR_INVALID_PARAM;
            }
            if (encoded.bytes.size() > kMaxEncodedValueBytes)
            {
                return T3D_ERR_OUT_OF_BOUND;
            }

            ByteReader reader(encoded.bytes);
            TResult ret = decodeVariantInternal(reader, encoded.kind, expectedType, out, 0);
            if (T3D_FAILED(ret))
            {
                out = RTTRVariant();
                return ret;
            }

            // 必须消费全部字节，不允许静默丢弃尾随脏数据
            if (!reader.atEnd())
            {
                out = RTTRVariant();
                return T3D_ERR_INVALID_PARAM;
            }

            return T3D_OK;
        }

        //----------------------------------------------------------------------

        TResult EditorObjectSnapshot::validateEncodedValueSchema(
            const EncodedValue &encoded, const RTTRType &expectedType)
        {
            RTTRVariant testDecode;
            return decodeVariant(encoded, expectedType, testDecode);
        }

        //----------------------------------------------------------------------

        TResult EditorObjectSnapshot::remapEncodedValueUUIDs(EncodedValue &encoded,
            const UUIDRemapTable &remapTable)
        {
            // 仅对明确标注为场景 GameObject / Component 引用的值重写；
            // kAssetRef / kPrefabTemplateKey / kPlainUUID / kPlainValue 一律保持原值！
            if (encoded.refSemantics != RefSemantics::kGameObjectRef
                && encoded.refSemantics != RefSemantics::kComponentRef)
            {
                return T3D_OK;
            }

            if (encoded.kind == EncodedValueKind::kUUID)
            {
                RTTRVariant decoded;
                TResult ret = decodeVariant(encoded, RTTRType::get<UUID>(), decoded);
                if (T3D_FAILED(ret))
                {
                    return ret;
                }
                UUID id = decoded.get_value<UUID>();
                auto it = remapTable.find(id);
                if (it != remapTable.end())
                {
                    id = it->second;
                    return encodeVariant(RTTRVariant(id), encoded.refSemantics, encoded);
                }
                return T3D_OK;
            }

            if (encoded.kind == EncodedValueKind::kSequential)
            {
                RTTRVariant decoded;
                TResult ret = decodeVariant(encoded, RTTRType::get<TArray<UUID>>(), decoded);
                if (T3D_FAILED(ret))
                {
                    return ret;
                }
                TArray<UUID> ids = decoded.get_value<TArray<UUID>>();
                bool changed = false;
                for (UUID &id : ids)
                {
                    auto it = remapTable.find(id);
                    if (it != remapTable.end())
                    {
                        id = it->second;
                        changed = true;
                    }
                }
                if (changed)
                {
                    return encodeVariant(RTTRVariant(ids), encoded.refSemantics, encoded);
                }
                return T3D_OK;
            }

            return T3D_OK;
        }

        //----------------------------------------------------------------------

        TResult EditorObjectSnapshot::captureProperties(const RTTRObject &obj,
            const RTTRType &type, PropertyScope scope, PropertyBag &out)
        {
            out.clear();
            if (!obj.is_valid() || !type.is_valid())
            {
                return T3D_ERR_INVALID_PARAM;
            }

            for (const auto &prop : type.get_properties())
            {
                if (shouldSkipProperty(type, prop, scope))
                {
                    continue;
                }

                const String propName = prop.get_name().to_string();
                const RTTRVariant val = prop.get_value(obj);
                if (!val.is_valid())
                {
                    continue;
                }

                const RefSemantics sem = classifyPropertyRefSemantics(type, propName, prop);
                EncodedValue encoded;
                TResult ret = encodeVariant(val, sem, encoded);
                if (T3D_FAILED(ret))
                {
                    return ret;
                }

                out.setOrInsert(propName, encoded);
            }

            out.sortDeterministic();
            return T3D_OK;
        }

        //----------------------------------------------------------------------

        TResult EditorObjectSnapshot::applyProperty(RTTRObject &obj,
            const RTTRType &type, const String &propPath, const EncodedValue &value)
        {
            if (!obj.is_valid() || !type.is_valid() || propPath.empty() || !value.isValid())
            {
                return T3D_ERR_INVALID_PARAM;
            }

            const rttr::property prop = type.get_property(propPath);
            if (!prop.is_valid() || prop.is_readonly())
            {
                return T3D_ERR_NOT_FOUND;
            }

            RTTRVariant decoded;
            TResult ret = decodeVariant(value, prop.get_type(), decoded);
            if (T3D_FAILED(ret))
            {
                return ret;
            }

            // Camera::Order 走 Core 受控 trySetOrder，失败时返回错误且不污染状态
            if (propPath == "Order"
                && (type == RTTRType::get<Camera>() || type.is_derived_from(RTTRType::get<Camera>())))
            {
                Camera *cam = obj.try_convert<Camera>();
                if (cam != nullptr)
                {
                    return EditorObjectAccess::trySetCameraOrder(*cam, decoded.get_value<uint32_t>());
                }
            }

            if (!prop.set_value(obj, decoded))
            {
                return T3D_ERR_FAIL;
            }

            return T3D_OK;
        }

        //----------------------------------------------------------------------

        TResult EditorObjectSnapshot::applyPropertyBag(RTTRObject &obj,
            const RTTRType &type, const PropertyBag &bag)
        {
            for (const auto &entry : bag.entries)
            {
                TResult ret = applyProperty(obj, type, entry.path, entry.value);
                if (T3D_FAILED(ret))
                {
                    return ret;
                }
            }
            return T3D_OK;
        }

        //----------------------------------------------------------------------

        TResult EditorObjectSnapshot::captureComponent(Scene &scene,
            const UUID &ownerId, const UUID &componentId, ComponentRecord &out)
        {
            out = ComponentRecord{};

            Component *comp = nullptr;
            TResult ret = EditorObjectAccess::resolveComponent(scene, ownerId, componentId, comp);
            if (T3D_FAILED(ret))
            {
                return ret;
            }

            TArray<GameObject::ComponentLayoutEntry> layout;
            ret = EditorObjectAccess::readComponentLayout(scene, ownerId, layout);
            if (T3D_FAILED(ret))
            {
                return ret;
            }

            bool foundLayout = false;
            for (const auto &item : layout)
            {
                if (item.componentId == componentId)
                {
                    out.componentIndex = item.componentIndex;
                    out.hasSlotHint = true;
                    out.slotKind = item.slotKind;
                    out.presetSlotKey = item.presetSlotKey;
                    out.fallbackSlotKey = item.fallbackSlotKey;
                    out.indexInSlot = item.indexInSlot;
                    foundLayout = true;
                    break;
                }
            }

            if (!foundLayout)
            {
                return T3D_ERR_NOT_FOUND;
            }

            const RTTRType compType = comp->get_type();
            out.ownerId = ownerId;
            out.componentId = componentId;
            out.typeName = compType.get_name().to_string();
            out.enabled = comp->isEnabled();

            // Renderable::mRenderBound 不是 TPROPERTY，必须显式捕获 Bound UUID
            if (Renderable *renderable = dynamic_cast<Renderable *>(comp))
            {
                if (Bound *bound = renderable->getRenderBound())
                {
                    out.renderBoundUUID = bound->getUUID();
                }
            }

            RTTRObject rttrObj(comp);
            ret = captureProperties(rttrObj, compType, PropertyScope::kAllSerialized, out.properties);
            if (T3D_FAILED(ret))
            {
                out = ComponentRecord{};
                return ret;
            }

            return T3D_OK;
        }

        //----------------------------------------------------------------------

        TResult EditorObjectSnapshot::captureComponentDefault(GameObject &owner,
            const RTTRType &type, PropertyScope scope, PropertyBag &out)
        {
            out.clear();
            if (!type.is_valid())
            {
                return T3D_ERR_INVALID_PARAM;
            }

            // 通过离图延迟构造读取类型默认值：不进入全局 Component 注册表，离开作用域直接销毁
            ComponentPtr tempComp;
            const UUID tempUUID = UUID::generate();
            TResult ret = owner.createDetachedComponent(type, tempUUID, tempComp);
            if (T3D_FAILED(ret) || tempComp == nullptr)
            {
                return T3D_FAILED(ret) ? ret : T3D_ERR_FAIL;
            }

            RTTRObject rttrObj(tempComp.get());
            return captureProperties(rttrObj, type, scope, out);
        }

        //----------------------------------------------------------------------

        TResult EditorObjectSnapshot::captureGraph(Scene &scene,
            const TArray<UUID> &rootIds, ObjectGraphSnapshot &out)
        {
            out.clear();
            if (rootIds.empty())
            {
                return T3D_ERR_INVALID_PARAM;
            }

            // 去重并做基础合法性检查（禁止 Scene 根、待销毁节点、跨场景节点）
            TArray<UUID> uniqueIds;
            std::unordered_set<UUID, UUIDHash, UUIDEqual> selectedSet;
            for (const UUID &id : rootIds)
            {
                if (id == UUID::INVALID)
                {
                    return T3D_ERR_INVALID_ID;
                }
                if (EditorObjectAccess::isSceneRoot(scene, id))
                {
                    return T3D_ERR_INVALID_PARAM;
                }
                GameObject *obj = nullptr;
                TResult ret = EditorObjectAccess::resolveGameObject(scene, id, obj);
                if (T3D_FAILED(ret))
                {
                    return ret;
                }
                if (selectedSet.insert(id).second)
                {
                    uniqueIds.push_back(id);
                }
            }

            // 祖先剪枝：若节点的任一祖先也在选集中，则跳过该节点，防止同一子树重复采集
            TArray<UUID> prunedRoots;
            for (const UUID &id : uniqueIds)
            {
                if (!isAncestorInSet(scene, id, selectedSet))
                {
                    prunedRoots.push_back(id);
                }
            }

            std::unordered_set<UUID, UUIDHash, UUIDEqual> graphInternalIDs;

            // 前序遍历递归采集单棵子树（零活对象构造）
            TFunction<TResult(GameObject *, const UUID &, size_t)> collectSubtree =
                [&](GameObject *nodeObj, const UUID &parentId, size_t childIndex) -> TResult
            {
                if (nodeObj == nullptr)
                {
                    return T3D_ERR_INVALID_POINTER;
                }

                const UUID nodeId = nodeObj->getUUID();
                graphInternalIDs.insert(nodeId);

                NodeRecord rec;
                rec.nodeId = nodeId;
                rec.name = nodeObj->getName();
                rec.activeSelf = nodeObj->isActive();
                rec.cameraMask = nodeObj->getCameraMask();
                rec.parentId = parentId;
                rec.childIndex = childIndex;

                // 按组件布局顺序采集所有组件
                TArray<GameObject::ComponentLayoutEntry> layout;
                TResult ret = EditorObjectAccess::readComponentLayout(scene, nodeId, layout);
                if (T3D_FAILED(ret))
                {
                    return ret;
                }

                for (const auto &entry : layout)
                {
                    ComponentRecord compRec;
                    ret = captureComponent(scene, nodeId, entry.componentId, compRec);
                    if (T3D_FAILED(ret))
                    {
                        return ret;
                    }
                    graphInternalIDs.insert(compRec.componentId);
                    rec.components.push_back(std::move(compRec));
                }

                // 采集子 TransformNode 列表
                TArray<GameObject *> children;
                if (TransformNode *tn = nodeObj->getTransformNode())
                {
                    const auto &childNodes = tn->getChildren();
                    for (const auto &childNode : childNodes)
                    {
                        TransformNode *childTN = smart_pointer_cast<TransformNode>(childNode).get();
                        if (childTN != nullptr && childTN->getGameObject() != nullptr)
                        {
                            GameObject *childGO = childTN->getGameObject();
                            rec.childIds.push_back(childGO->getUUID());
                            children.push_back(childGO);
                        }
                    }
                }

                out.nodes.push_back(std::move(rec));

                for (size_t i = 0; i < children.size(); ++i)
                {
                    ret = collectSubtree(children[i], nodeId, i);
                    if (T3D_FAILED(ret))
                    {
                        return ret;
                    }
                }
                return T3D_OK;
            };

            for (const UUID &rootId : prunedRoots)
            {
                GameObject *rootObj = nullptr;
                TResult ret = EditorObjectAccess::resolveGameObject(scene, rootId, rootObj);
                if (T3D_FAILED(ret))
                {
                    out.clear();
                    return ret;
                }

                UUID parentId = UUID::INVALID;
                size_t childIndex = 0;
                ret = EditorObjectAccess::readParentAndSiblingIndex(scene, rootId, parentId, childIndex);
                if (T3D_FAILED(ret))
                {
                    out.clear();
                    return ret;
                }

                GraphPlacement placement;
                placement.rootId = rootId;
                placement.parentId = parentId;
                placement.childIndex = childIndex;
                out.roots.push_back(placement);

                ret = collectSubtree(rootObj, parentId, childIndex);
                if (T3D_FAILED(ret))
                {
                    out.clear();
                    return ret;
                }
            }

            // 采集显式指向对象图之外的外部对象/组件引用边
            for (const auto &node : out.nodes)
            {
                for (const auto &comp : node.components)
                {
                    for (const auto &prop : comp.properties.entries)
                    {
                        if (prop.value.refSemantics != RefSemantics::kGameObjectRef
                            && prop.value.refSemantics != RefSemantics::kComponentRef)
                        {
                            continue;
                        }
                        TArray<UUID> referenced;
                        collectUUIDsFromEncodedValue(prop.value, referenced);
                        for (const UUID &target : referenced)
                        {
                            if (graphInternalIDs.find(target) == graphInternalIDs.end())
                            {
                                ExternalRefEdge edge;
                                edge.sourceOwnerId = node.nodeId;
                                edge.sourceComponentId = comp.componentId;
                                edge.propertyPath = prop.path;
                                edge.targetId = target;
                                edge.semantics = prop.value.refSemantics;
                                out.externalRefs.push_back(std::move(edge));
                            }
                        }
                    }
                }
            }

            return T3D_OK;
        }

        //----------------------------------------------------------------------

        TResult EditorObjectSnapshot::prepareGraph(const ObjectGraphSnapshot &source,
            PrepareGraphMode mode, ObjectGraphSnapshot &out, UUIDRemapTable *outRemap)
        {
            out.clear();
            if (outRemap != nullptr)
            {
                outRemap->clear();
            }

            if (source.empty())
            {
                return T3D_ERR_INVALID_PARAM;
            }

            if (mode == PrepareGraphMode::kPreserveIds)
            {
                out = source;
                return T3D_OK;
            }

            // 两遍纯值重映射：跨多根共享同一张 oldToNew 表，零活对象构造
            UUIDRemapTable remap;

            // Pass 1：为图内全部 Node 和 Component 一次性生成新 UUID
            for (const auto &node : source.nodes)
            {
                if (remap.find(node.nodeId) == remap.end())
                {
                    remap.emplace(node.nodeId, UUID::generate());
                }
                for (const auto &comp : node.components)
                {
                    if (remap.find(comp.componentId) == remap.end())
                    {
                        remap.emplace(comp.componentId, UUID::generate());
                    }
                }
            }

            auto mapIfPresent = [&remap](const UUID &id) -> UUID
            {
                auto it = remap.find(id);
                return (it != remap.end()) ? it->second : id;
            };

            // Pass 2：按共享表纯值重写根定位、节点、组件布局、RenderBound 与显式场景引用
            out = source;

            for (auto &root : out.roots)
            {
                root.rootId = mapIfPresent(root.rootId);
                root.parentId = mapIfPresent(root.parentId);
            }

            for (auto &node : out.nodes)
            {
                node.nodeId = mapIfPresent(node.nodeId);
                node.parentId = mapIfPresent(node.parentId);
                for (UUID &cid : node.childIds)
                {
                    cid = mapIfPresent(cid);
                }
                for (auto &comp : node.components)
                {
                    comp.ownerId = mapIfPresent(comp.ownerId);
                    comp.componentId = mapIfPresent(comp.componentId);
                    if (comp.renderBoundUUID != UUID::INVALID)
                    {
                        comp.renderBoundUUID = mapIfPresent(comp.renderBoundUUID);
                    }
                    for (auto &prop : comp.properties.entries)
                    {
                        TResult ret = remapEncodedValueUUIDs(prop.value, remap);
                        if (T3D_FAILED(ret))
                        {
                            out.clear();
                            return ret;
                        }
                    }
                }
            }

            for (auto &edge : out.externalRefs)
            {
                edge.sourceOwnerId = mapIfPresent(edge.sourceOwnerId);
                edge.sourceComponentId = mapIfPresent(edge.sourceComponentId);
                edge.targetId = mapIfPresent(edge.targetId);
            }

            if (outRemap != nullptr)
            {
                *outRemap = std::move(remap);
            }

            return T3D_OK;
        }
    }
}
