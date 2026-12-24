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

#ifndef __T3D_MATERIAL_H__
#define __T3D_MATERIAL_H__


#include "T3DShader.h"
#include "Resource/T3DResource.h"
#include "Material/T3DShaderConstantParam.h"
#include "Material/T3DShaderSamplerParam.h"
#include "Material/T3DTechnique.h"
#include "Material/T3DTechniqueInstance.h"


/**
 * Shader "Name"
 * {
 *      Properties
 *      {
 *          // [optional: attribute] name("display text in Inspector", type name) = default value
 *          _IntegerName ("Integer display name", Integer) = 1
 *          _FloatName ("Float display name", Float) = 0.5
 *          _RangeName ("Float with range", Range(0.0, 1.0)) = 0.5
 *          _TextureName ("Texture2D display name", 2D) = "" {}
 *          _RedTextureName ("Texture2D display name", 2D) = "red" {}
 *          _Texture2DArrayName ("Texture2DArray display name", 2DArray) = ""
 *          _Texture2DName ("Texture3D", 3D) = "" {}
 *          _CubemapName ("Cubemap", Cube) = "" {}
 *          _CubemapArrayName ("CubemapArray", CubeArray) = "" {}
 *          _ColorName("Example color", Color) = (.25, .5, .5, 1)
 *          _VectorName ("Example vector", Vector) = (.25, .5, .5, 1)
 *      }
 *
 *      SubShader
 *      {
 *          LOD 100
 *          Tags { "ExampleSubShaderTagKey" = "ExampleSubShaderTagValue" }
 *          
 *          AlphaToMask On      // AlphaToMask <state>
 *
 *          // render target    Integer             range 0 through 7
 *          // state            Off
 *          // factor           One	                The value of this input is one. Use this to use the value of the source or the destination color.
 *          //                  Zero                The value of this input is zero. Use this to remove either the source or the destination values.
 *          //                  SrcColor            The GPU multiplies the value of this input by the source color value.
 *          //                  SrcAlpha            The GPU multiplies the value of this input by the source alpha value.
 *          //                  SrcAlphaSaturate    The GPU multiplies the value of this input by the minimum value of source alpha and (1 - destination alpha)
 *          //                  DstColor            The GPU multiplies the value of this input by the frame buffer source color value.
 *          //                  DstAlpha            The GPU multiplies the value of this input by the frame buffer source alpha value.
 *          //                  OneMinusSrcColor    The GPU multiplies the value of this input by (1 - source color).
 *          //                  OneMinusSrcAlpha    The GPU multiplies the value of this input by (1 - source alpha).
 *          //                  OneMinusDstColor    The GPU multiplies the value of this input by (1 - destination color).
 *          //                  OneMinusDstAlpha    The GPU multiplies the value of this input by (1 - destination alpha).
 *          Blend Off                   // Blend <state>
 *          Blend 1 Off                 // Blend <render target> <state>
 *          Blend One Zero              // Blend <source factor> <destination factor>
 *          Blend 1 One Zero            // Blend <render target> <source factor> <destination factor>
 *          Blend One Zero, Zero One    // Blend <source factor RGB> <destination factor RGB>, <source factor alpha> <destination factor alpha>
 *          Blend 1 One Zero, Zero One  // Blend <render target> <source factor RGB> <destination factor RGB>, <source factor alpha> <destination factor alpha>
 *
 *          // operation    Add	                Add source and destination together.
 *          //              Sub	                Subtract destination from source.
 *          //              RevSub              Subtract source from destination.
 *          //              Min	                Use the smaller of source and destination. (See note 1)
 *          //              Max	                Use the larger of source and destination. (See note 1)
 *          //              LogicalClear        Logical operation: Clear (0) (See note 2)
 *          //              LogicalSet          Logical operation: Set (1) (See note 2)
 *          //              LogicalCopy         Logical operation: Copy (s) (See note 2)
 *          //              LogicalCopyInverted	Logical operation: Copy inverted (!s) 2
 *          //              LogicalNoop	        Logical operation: Noop (d) (See note 2)
 *          //              LogicalInvert       Logical operation: Invert (!d) (See note 2)
 *          //              LogicalAnd          Logical operation: And (s & d) (See note 2)
 *          //              LogicalNand	        Logical operation: Nand !(s & d) (See note 2)
 *          //              LogicalOr           Logical operation: Or (s | d) (See note 2)
 *          //              LogicalNor          Logical operation: Nor !(s | d) (See note 2)
 *          //              LogicalXor          Logical operation: Xor (s ^ d) (See note 2)
 *          //              LogicalEquiv        Logical operation: Equivalence !(s ^ d) (See note 2)
 *          //              LogicalAndReverse   Logical operation: Reverse And (s & !d) (See note 2)
 *          //              LogicalAndInverted  Logical operation: Inverted And (!s & d) (See note 2)
 *          //              LogicalOrReverse    Logical operation: Reverse Or (s | !d) (See note 2)
 *          //              LogicalOrInverted   Logical operation: Inverted Or (!s | d) (See note 2)
 *          //              Multiply            Advanced OpenGL blending operation: Multiply (See note 3)
 *          //              Screen              Advanced OpenGL blending operation: Screen (See note 3)
 *          //              Overlay             Advanced OpenGL blending operation: Overlay (See note 3)
 *          //              Darken              Advanced OpenGL blending operation: Darken (See note 3)
 *          //              Lighten             Advanced OpenGL blending operation: Lighten (See note 3)
 *          //              ColorDodge          Advanced OpenGL blending operation: ColorDodge (See note 3)
 *          //              ColorBurn           Advanced OpenGL blending operation: ColorBurn (See note 3)
 *          //              HardLight           Advanced OpenGL blending operation: HardLight (See note 3)
 *          //              SoftLight           Advanced OpenGL blending operation: SoftLight (See note 3)
 *          //              Difference          Advanced OpenGL blending operation: Difference (See note 3)
 *          //              Exclusion           Advanced OpenGL blending operation: Exclusion (See note 3)
 *          //              HSLHue              Advanced OpenGL blending operation: HSLHue (See note 3)
 *          //              HSLSaturation       Advanced OpenGL blending operation: HSLSaturation (See note 3)
 *          //              HSLColor            Advanced OpenGL blending operation: HSLColor (See note 3)
 *          //              HSLLuminosity       Advanced OpenGL blending operation: HSLLuminosity (See note 3)
 *          BlendOp Sub         // BlendOp <operation>
 *
 *          // render target    Integer, 0 through 7.                                               The render target index.
 *          // channels	        0                                                                   Enables color writes to the R, G, B, and A channels.
 *          //                  R                                                                   Enables color writes to the red channel.
 *          //                  G                                                                   Enables color writes to the green channel.
 *          //                  B                                                                   Enables color writes to the blue channel.
 *          //                  A                                                                   Enables color writes to the alpha channel.
 *          //                  Any combination of R, G, B, and A without spaces. For example: RB   Enables color writes to the given channels.
 *          ColorMask RGB       // ColorMask <channels>
 *          ColorMask RGB 2     // ColorMask <channels> <render target>
 *
 *          Conservative True   // Conservative <enabled>, <enable> - True or False
 *
 *          Cull Back       // Cull <state> , <state> - Back, Front, Off
 *
 *          // factor   Float, range –1 through 1.      Scales the maximum Z slope, also called the depth slope, to produce a variable depth offset for each polygon.
 *          //
 *          //                                          Polygons that are not parallel to the near and far clip planes have Z slope. Adjust this value to avoid visual artifacts on such polygons.
 *          // units    Float, range –1 through 1.      Scales the minimum resolvable depth buffer value, to produce a constant depth offset. The minimum depth resolvable depth buffer value (one unit) varies by device.
 *          //
 *          //                                          A negative value means that the GPU draws the polygon closer to the camera. A positive value means that the GPU draws the polygon further away from the camera.
 *          Offset 1, 1     // Offset <factor>, <units>
 *
 *          // Stencil
 *          // {
 *          //     Ref <ref>
 *          //     ReadMask <readMask>
 *          //     WriteMask <writeMask>
 *          //     Comp <comparisonOperation>
 *          //     Pass <passOperation>
 *          //     Fail <failOperation>
 *          //     ZFail <zFailOperation>
 *          //     CompBack <comparisonOperationBack>
 *          //     PassBack <passOperationBack>
 *          //     FailBack <failOperationBack>
 *          //     ZFailBack <zFailOperationBack>
 *          //     CompFront <comparisonOperationFront>
 *          //     PassFront <passOperationFront>
 *          //     FailFront <failOperationFront>
 *          //     ZFailFront <zFailOperationFront>
 *          // }
 *          //
 *          // Comparision operation :
 *          // Never    1   Never render pixels.
 *          // Less     2   Render pixels when their reference value is less than the current value in the stencil buffer.
 *          // Equal    3   Render pixels when their reference value is equal to the current value in the stencil buffer.
 *          // LEqual   4   Render pixels when their reference value is less than or equal to the current value in the stencil buffer.
 *          // Greater  5   Render pixels when their reference value is greater than the current value in the stencil buffer.
 *          // NotEqual 6   Render pixels when their reference value differs from the current value in the stencil buffer.
 *          // GEqual   7   Render pixels when their reference value is greater than or equal to the current value in the stencil buffer.
 *          // Always   8   Always render pixels.
 *          //
 *          // Stencil operation :
 *          // Keep	    0   Keep the current contents of the stencil buffer.
 *          // Zero     1   Write 0 into the stencil buffer.
 *          // Replace  2   Write the reference value into the buffer.
 *          // IncrSat  3   Increment the current value in the buffer. If the value is 255 already, it stays at 255.
 *          // DecrSat  4   Decrement the current value in the buffer. If the value is 0 already, it stays at 0.
 *          // Invert   5   Negate all the bits of the current value in the buffer.
 *          // IncrWrap 6   Increment the current value in the buffer. If the value is 255 already, it becomes 0.
 *          // DecrWrap 7   Decrement the current value in the buffer. If the value is 0 already, it becomes 255.
 *          Stencil
 *          {
 *              Ref 2
 *              Comp equal
 *              Pass keep
 *              ZFail decrWrap
 *          }
 *
 *          ZClip True  // ZClip [enabled]
 *
 *          // operation    Less        Draw geometry that is in front of existing geometry. Do not draw geometry that is at the same distance as or behind existing geometry.
 *          //              LEqual      Draw geometry that is in front of or at the same distance as existing geometry. Do not draw geometry that is behind existing geometry.
 *          //                          This is the default value.
 *          //              Equal       Draw geometry that is at the same distance as existing geometry. Do not draw geometry that is in front of or behind existing geometry.
 *          //              GEqual      Draw geometry that is behind or at the same distance as existing geometry. Do not draw geometry that is in front of existing geometry.
 *          //              Greater     Draw geometry that is behind existing geometry. Do not draw geometry that is at the same distance as or in front of existing geometry.
 *          //              NotEqual    Draw geometry that is not at the same distance as existing geometry. Do not draw geometry that is at the same distance as existing geometry.
 *          //              Always      No depth testing occurs. Draw all geometry, regardless of distance.
 *          ZTest Less  // ZTest [operation]
 *
 *          ZWrite Off  // ZWrite [state]
 *
 *          UsePass "Shader object name/PASS NAME IN UPPERCASE"
 *          GrabPass { "ExampleTextureName" }
 *
 *          Pass
 *          {
 *              Name "ExamplePassName"                          // <optional: name>
 *              Tags { "ExampleTagKey" = "ExampleTagValue" }    // <optional: tags>
 *              // <optional: commands>
 *              // <optional: shader code>
 *          }
 *      }
 *
 *      Fallback "fallback"
 * }
 */ 


namespace Tiny3D
{
    using TechniqueInstances = TList<TechniqueInstancePtr>;

    /**
     * \brief 材质资源：保存 Shader 引用、常量与采样器取值，以及 TechniqueInstance 列表
     */
    TCLASS()
    class T3D_ENGINE_API Material : public Resource
    {
        TRTTI_ENABLE(Resource)
        TRTTI_FRIEND
        
    public:
        /**
         * \brief 创建未绑定 Shader 的 Material
         * \param [in] name : 材质名称，传给 Resource
         * \return 新建的 Material 智能指针
         */
        static MaterialPtr create(const String &name);

        /**
         * \brief 创建并绑定指定 Shader 的 Material
         * \param [in] name : 材质名称
         * \param [in] shader : 关联的 Shader；构造时读取其 UUID，不可为 nullptr
         * \return 新建的 Material 智能指针
         */
        static MaterialPtr create(const String &name, Shader *shader);

        /// 析构函数，函数体为空
        ~Material() override;

        /**
         * \brief 返回资源类型
         * \return Type::kMaterial
         */
        Type getType() const override;

        /**
         * \brief 让已有 TechniqueInstance 切换 Shader 关键字
         * \param [in] enableKeys : 要启用的关键字，原样传给 TechniqueInstance::switchKeywords
         * \param [in] disableKey : 要禁用的关键字，原样传给 TechniqueInstance::switchKeywords
         * \return mCurTechnique 为空且 mTechInstances 为空时返回 T3D_ERR_INVALID_POINTER。
         *         否则遍历每个非空 TechniqueInstance 并调用 switchKeywords，失败码会留下（多次失败时为最后一次）；
         *         列表为空且 mCurTechnique 非空时只调用这一次并返回其结果。没有失败时返回 T3D_OK
         * \note 列表非空时跳过其中的空指针。若列表非空但元素全为空，则直接返回 T3D_OK
         */
        TResult switchKeywords(const StringArray &enableKeys, const StringArray &disableKey);

        /**
         * \brief 查询关键字是否启用
         * \param [in] keyword : 关键字名称，函数体未读取
         * \return 固定返回 false
         */
        bool isKeywordEnable(const String &keyword) const;

        /**
         * \brief 返回当前 TechniqueInstance 已启用的关键字
         * \return mCurTechnique 非空时返回其列表；否则返回 StringUtil::kEmptyStringArray
         */
        const StringArray &getEnabledKeywords() const
        {
            return mCurTechnique != nullptr ? mCurTechnique->getEnabledKeywords() : StringUtil::kEmptyStringArray;
        }

        /**
         * \brief 返回当前 TechniqueInstance 已禁用的关键字
         * \return mCurTechnique 非空时返回其列表；否则返回 StringUtil::kEmptyStringArray
         */
        const StringArray &getDisabledKeywords() const
        {
            return mCurTechnique != nullptr ? mCurTechnique->getDisabledKeywords() : StringUtil::kEmptyStringArray;
        }

        /**
         * \brief 写入 int32_t 常量，并同步到 TechniqueInstance
         * \param [in] name : 常量名称
         * \param [in] value : 要写入的值
         * \note 仅当 mConstantValues 已有同名项时更新它；ShaderConstantValue::setInteger 会断言类型为 DT_INTEGER。
         *       然后写入每个非空 TechniqueInstance；mTechInstances 为空且 mCurTechnique 非空时改为写入 mCurTechnique
         */
        void setInteger(const String &name, int32_t value);

        /**
         * \brief 读取 int32_t 常量
         * \param [in] name : 常量名称
         * \return 同名项存在时返回 ShaderConstantValue::getInteger 的结果；否则返回 0
         */
        int32_t getInteger(const String &name) const;

        /**
         * \brief 判断是否存在字节数等于 sizeof(int32_t) 的同名常量
         * \param [in] name : 常量名称
         * \return 找到且 getDataSize() 等于 sizeof(int32_t) 时返回 true
         */
        bool hasInteger(const String &name) const;

        /**
         * \brief 写入 float32_t 常量，并同步到 TechniqueInstance
         * \param [in] name : 常量名称
         * \param [in] value : 要写入的值
         * \note 仅当 mConstantValues 已有同名项时更新它；ShaderConstantValue::setFloat 会断言类型为 DT_FLOAT。
         *       然后写入每个非空 TechniqueInstance；mTechInstances 为空且 mCurTechnique 非空时改为写入 mCurTechnique
         */
        void setFloat(const String &name, float32_t value);

        /**
         * \brief 读取 float32_t 常量
         * \param [in] name : 常量名称
         * \return 同名项存在时返回 ShaderConstantValue::getFloat 的结果；否则返回 0
         */
        float32_t getFloat(const String &name) const;

        /**
         * \brief 判断是否存在字节数等于 sizeof(float32_t) 的同名常量
         * \param [in] name : 常量名称
         * \return 找到且 getDataSize() 等于 sizeof(float32_t) 时返回 true
         */
        bool hasFloat(const String &name) const;

        /**
         * \brief 写入 float 数组常量，并同步到 TechniqueInstance
         * \param [in] name : 常量名称
         * \param [in] values : 要写入的数组
         * \note 仅当 mConstantValues 已有同名项时更新它；ShaderConstantValue::setFloatArray 会断言类型为 DT_FLOAT_ARRAY，且字节数等于数组大小。
         *       然后写入每个非空 TechniqueInstance；mTechInstances 为空且 mCurTechnique 非空时改为写入 mCurTechnique
         */
        void setFloatArray(const String &name, const FloatArray &values);

        /**
         * \brief 读取 float 数组常量
         * \param [in] name : 常量名称
         * \return 同名项存在时返回 ShaderConstantValue::getFloatArray 的结果（该读取会断言类型为 DT_FLOAT_ARRAY 且字节数大于 sizeof(float32_t)）；否则返回空 FloatArray
         */
        FloatArray getFloatArray(const String &name) const;

        /**
         * \brief 写入颜色常量，并同步到 TechniqueInstance
         * \param [in] name : 常量名称
         * \param [in] value : 要写入的颜色
         * \note 仅当 mConstantValues 已有同名项时更新它；ShaderConstantValue::setColor 会断言类型为 DT_COLOR 或 DT_VECTOR4。
         *       然后写入每个非空 TechniqueInstance；mTechInstances 为空且 mCurTechnique 非空时改为写入 mCurTechnique
         */
        void setColor(const String &name, const ColorRGBA &value);

        /**
         * \brief 读取颜色常量
         * \param [in] name : 常量名称
         * \return 同名项存在时返回 ShaderConstantValue::getColor 的副本；否则返回默认构造的 ColorRGBA
         */
        ColorRGBA getColor(const String &name) const;

        /**
         * \brief 判断是否存在字节数等于 sizeof(ColorRGBA) 的同名常量
         * \param [in] name : 常量名称
         * \return 找到且 getDataSize() 等于 sizeof(ColorRGBA) 时返回 true
         */
        bool hasColor(const String &name) const;

        /**
         * \brief 写入颜色数组常量，并同步到 TechniqueInstance
         * \param [in] name : 常量名称
         * \param [in] values : 要写入的颜色数组
         * \note 仅当 mConstantValues 已有同名项时更新它；ShaderConstantValue::setColorArray 会断言类型为 DT_COLOR_ARRAY 或 DT_VECTOR4_ARRAY，且字节数等于数组大小。
         *       然后写入每个非空 TechniqueInstance；mTechInstances 为空且 mCurTechnique 非空时改为写入 mCurTechnique
         */
        void setColorArray(const String &name, const ColorArray &values);

        /**
         * \brief 读取颜色数组常量
         * \param [in] name : 常量名称
         * \return 同名项存在时返回 ShaderConstantValue::getColorArray 的结果（该读取会断言类型为 DT_COLOR_ARRAY 或 DT_VECTOR4_ARRAY，且字节数大于 sizeof(ColorRGBA)）；否则返回空 ColorArray
         */
        ColorArray getColorArray(const String &name) const;

        /**
         * \brief 判断同名常量的字节数是否为 sizeof(ColorRGBA) 的整数倍
         * \param [in] name : 常量名称
         * \return 找到且 getDataSize() 能被 sizeof(ColorRGBA) 整除时返回 true（含字节数为 0）
         */
        bool hasColorArray(const String &name) const;

        /**
         * \brief 写入 Vector4 常量，并同步到 TechniqueInstance
         * \param [in] name : 常量名称
         * \param [in] value : 要写入的向量
         * \note 仅当 mConstantValues 已有同名项时更新它；ShaderConstantValue::setVector 会断言类型为 DT_VECTOR4。
         *       然后写入每个非空 TechniqueInstance；mTechInstances 为空且 mCurTechnique 非空时改为写入 mCurTechnique
         */
        void setVector(const String &name, const Vector4 &value);

        /**
         * \brief 读取 Vector4 常量
         * \param [in] name : 常量名称
         * \return 同名项存在时返回 ShaderConstantValue::getVector 的副本；否则返回默认构造的 Vector4
         */
        Vector4 getVector(const String &name) const;

        /**
         * \brief 判断是否存在字节数等于 sizeof(Vector4) 的同名常量
         * \param [in] name : 常量名称
         * \return 找到且 getDataSize() 等于 sizeof(Vector4) 时返回 true
         */
        bool hasVector(const String &name) const;

        /**
         * \brief 写入 Vector4 数组常量，并同步到 TechniqueInstance
         * \param [in] name : 常量名称
         * \param [in] values : 要写入的数组
         * \note 仅当 mConstantValues 已有同名项时更新它；ShaderConstantValue::setVectorArray 会断言类型为 DT_VECTOR4_ARRAY，且字节数等于数组大小。
         *       然后写入每个非空 TechniqueInstance；mTechInstances 为空且 mCurTechnique 非空时改为写入 mCurTechnique
         */
        void setVectorArray(const String &name, const Vector4Array &values);

        /**
         * \brief 读取 Vector4 数组常量
         * \param [in] name : 常量名称
         * \return 同名项存在时返回 ShaderConstantValue::getVectorArray 的结果（该读取会断言类型为 DT_VECTOR4_ARRAY 且字节数大于 sizeof(Vector4)）；否则返回空 Vector4Array
         */
        Vector4Array getVectorArray(const String &name) const;

        /**
         * \brief 判断同名常量的字节数是否为 sizeof(Vector4) 的整数倍
         * \param [in] name : 常量名称
         * \return 找到且 getDataSize() 能被 sizeof(Vector4) 整除时返回 true（含字节数为 0）
         */
        bool hasVectorArray(const String &name) const;
        
        /**
         * \brief 写入 Matrix4 常量，并同步到 TechniqueInstance
         * \param [in] name : 常量名称
         * \param [in] value : 要写入的矩阵
         * \note 仅当 mConstantValues 已有同名项时更新它；ShaderConstantValue::setMatrix 会断言类型为 DT_MATRIX4。
         *       然后写入每个非空 TechniqueInstance；mTechInstances 为空且 mCurTechnique 非空时改为写入 mCurTechnique
         */
        void setMatrix(const String &name, const Matrix4 &value);

        /**
         * \brief 读取 Matrix4 常量
         * \param [in] name : 常量名称
         * \return 同名项存在时返回 ShaderConstantValue::getMatrix 的副本；否则返回默认构造的 Matrix4
         */
        Matrix4 getMatrix(const String &name) const;

        /**
         * \brief 判断是否存在字节数等于 sizeof(Matrix4) 的同名常量
         * \param [in] name : 常量名称
         * \return 找到且 getDataSize() 等于 sizeof(Matrix4) 时返回 true
         */
        bool hasMatrix(const String &name) const;

        /**
         * \brief 写入 Matrix4 数组常量，并同步到 TechniqueInstance
         * \param [in] name : 常量名称
         * \param [in] values : 要写入的数组
         * \note 仅当 mConstantValues 已有同名项时更新它；ShaderConstantValue::setMatrixArray 会断言类型为 DT_MATRIX4_ARRAY，且字节数等于数组大小。
         *       然后写入每个非空 TechniqueInstance；mTechInstances 为空且 mCurTechnique 非空时改为写入 mCurTechnique
         */
        void setMatrixArray(const String &name, const Matrix4Array &values);

        /**
         * \brief 读取 Matrix4 数组常量
         * \param [in] name : 常量名称
         * \return 同名项存在时返回 ShaderConstantValue::getMatrixArray 的结果（该读取会断言类型为 DT_MATRIX4_ARRAY 且字节数大于 sizeof(Matrix4)）；否则返回空 Matrix4Array
         */
        Matrix4Array getMatrixArray(const String &name) const;

        /**
         * \brief 判断同名常量的字节数是否为 sizeof(Matrix4) 的整数倍
         * \param [in] name : 常量名称
         * \return 找到且 getDataSize() 能被 sizeof(Matrix4) 整除时返回 true（含字节数为 0）
         */
        bool hasMatrixArray(const String &name) const;
        
        /**
         * \brief 写入采样器的纹理 UUID，并同步到 TechniqueInstance
         * \param [in] name : 采样器名称
         * \param [in] uuid : 纹理资源 UUID
         * \param [in] subresource : 可选纹理子资源范围，默认整张纹理
         * \note 仅当 mSamplerValues 已有同名项时更新它。
         *       然后写入每个非空 TechniqueInstance；mTechInstances 为空且 mCurTechnique 非空时改为写入 mCurTechnique
         */
        void setTexture(const String &name, const UUID &uuid,
            const TextureSubresource &subresource = TextureSubresource());

        /**
         * \brief 按纹理指针设置只读纹理（SRV）及可选子资源范围，并同步到 TechniqueInstance
         * \param [in] name : 采样器或纹理名称
         * \param [in] texture : 目标纹理（nullptr 表示解绑）
         * \param [in] subresource : 可选纹理子资源范围，默认整张纹理
         */
        void setTexture(const String &name, Texture *texture,
            const TextureSubresource &subresource = TextureSubresource());

        /**
         * \brief 设置可写纹理（UAV）及可选子资源范围，并同步到 TechniqueInstance
         * \param [in] name : UAV 参数名（u# 寄存器）
         * \param [in] texture : 目标纹理（需带 kGPUUnorderedAccess；nullptr 表示解绑）
         * \param [in] subresource : 可选子资源范围（如 TextureSubresource::mip(i)），默认 mip 0
         */
        void setRWTexture(const String &name, Texture *texture,
            const TextureSubresource &subresource = TextureSubresource());

        /**
         * \brief 设置可写缓冲（UAV）及可选隐藏计数器初始值，并同步到 TechniqueInstance
         * \param [in] name : UAV 参数名（u# 寄存器）
         * \param [in] buffer : 目标可读写缓冲（nullptr 表示解绑）
         * \param [in] initialCount : 隐藏计数器初始值，默认 kKeepUAVCounter（UINT32_MAX）
         */
        void setRWBuffer(const String &name, RenderBuffer *buffer,
            uint32_t initialCount = kKeepUAVCounter);

        /**
         * \brief 读取采样器绑定的纹理 UUID
         * \param [in] name : 采样器名称
         * \return 同名项存在时返回其纹理 UUID；否则返回 UUID::INVALID
         */
        const UUID &getTexture(const String &name) const;

        /**
         * \brief 判断 mSamplerValues 中是否有同名采样器
         * \param [in] name : 采样器名称
         * \return 找到返回 true
         */
        bool hasTexture(const String &name) const;

        /// 返回 mShaderUUID
        TPROPERTY(RTTRFuncName="Shader", RTTRFuncType="getter")
        const UUID &getShaderUUID() const { return mShaderUUID; }

        /// 返回 mSamplerValues
        TPROPERTY(RTTRFuncName="SamplerValues", RTTRFuncType="getter")
        const ShaderSamplerValues &getSamplerValues() const { return mSamplerValues; }

        /// 返回 mShader，未绑定时为 nullptr
        ShaderPtr getShader() const { return mShader; }

        /**
         * \brief 返回当前 TechniqueInstance；生效 LOD 上限变化时先重选
         * \return mCurTechnique，可能为 nullptr
         * \note 生效上限来自 computeEffectiveMaxLOD。与 mLastEffectiveMaxLOD 不同时，先更新该缓存，再调用 selectTechniqueByLOD
         */
        TechniqueInstancePtr getCurrentTechnique() const;

        /**
         * \brief 按 LOD 上限从 mTechInstances 选出 TechniqueInstance 并记为当前
         * \param [in] maxLOD : 调用方给出的上限；实际比较使用 min(maxLOD, computeEffectiveMaxLOD())
         * \return mTechInstances 为空时返回现有 mCurTechnique，不改选中结果，可能为 nullptr。
         *         否则写入 mCurTechnique 并返回，优先级为：lod 大于 0 且不超过实际上限者中 lod 最大的实例；
         *         否则第一个 lod 为 0 的实例；否则 lod 大于 0 中 lod 最小的实例；否则列表首元素。
         *         Technique 为空的实例会被跳过
         */
        TechniqueInstancePtr selectTechniqueByLOD(uint32_t maxLOD);

        /// 返回 mTechInstances
        const TechniqueInstances &getTechniqueInstances() const { return mTechInstances; }

        /// 返回用于 BlendFactor::kBlendConstant / kOneMinusBlendConstant 的实例混合常量（默认 ColorRGBA::WHITE）
        TPROPERTY(RTTRFuncName="BlendConstant", RTTRFuncType="getter")
        const ColorRGBA &getBlendConstant() const { return mBlendConstant; }

        /// 设置用于 BlendFactor::kBlendConstant / kOneMinusBlendConstant 的实例混合常量
        TPROPERTY(RTTRFuncName="BlendConstant", RTTRFuncType="setter")
        void setBlendConstant(const ColorRGBA &color) { mBlendConstant = color; }
        
    private:
        /// 私有默认构造，委托 Material("")，供 RTTR 使用
        Material() : Material("") {}

        /// 只写入 mShaderUUID
        TPROPERTY(RTTRFuncName="Shader", RTTRFuncType="setter")
        void setShaderUUID(const UUID &uuid) { mShaderUUID = uuid; }

        /// 只把 mSamplerValues 替换为 values
        TPROPERTY(RTTRFuncName="SamplerValues", RTTRFuncType="setter")
        void setSamplerValues(const ShaderSamplerValues &values) { mSamplerValues = values; }

        /// 返回 mConstantValues
        TPROPERTY(RTTRFuncName="ConstantValues", RTTRFuncType="getter")
        const ShaderConstantValues &getConstantValues() const { return mConstantValues; }

        /// 只把 mConstantValues 替换为 values
        TPROPERTY(RTTRFuncName="ConstantValues", RTTRFuncType="setter")
        void setConstantValues(const ShaderConstantValues &values) { mConstantValues = values; }
        
    protected:
        /**
         * \brief 以名称构造未绑定 Shader 的 Material
         * \param [in] name : 材质名称
         */
        Material(const String &name);

        /**
         * \brief 以名称构造并绑定 Shader
         * \param [in] name : 材质名称
         * \param [in] shader : 关联的 Shader，立即保存其 UUID 与指针，不可为 nullptr
         */
        Material(const String &name, Shader *shader);
        
        /**
         * \brief 克隆出同名 Material，并拷贝属性与 TechniqueInstance
         * \return 新建的 Material 智能指针
         */
        ResourcePtr clone() const override;

        /**
         * \brief 从源 Material 拷贝常量、采样器、Shader 引用与 TechniqueInstance
         * \param [in] src : 源资源，按 Material 静态转换后读取，不可为 nullptr
         * \note 先调用 Resource::cloneProperties：生成新 UUID，并复制名称、文件名、状态与完成回调。
         *       常量与采样器各自 clone 后 emplace 进现有表，同名键保留原条目。
         *       mShader 与 mShaderUUID 与源对象指向同一 Shader。
         *       TechniqueInstance 先清空再按源列表 clone(this)，与源 mCurTechnique 对应的克隆成为当前实例；
         *       源当前实例不在该列表中时，再单独克隆它。最后复制 mLastEffectiveMaxLOD
         */
        void cloneProperties(const Resource * const src) override;

        /**
         * \brief 创建回调：编译并反射 Shader，然后建立 TechniqueInstance
         * \return 先调用 Resource::onCreate，失败则返回其结果；否则返回 init(true, nullptr) 的结果
         */
        TResult onCreate() override;
        
        /**
         * \brief 加载回调：按 mShaderUUID 加载 Shader，再初始化 TechniqueInstance
         * \param [in] archive : 来源档案，传给 Resource::onLoad，并用于加载采样器纹理
         * \return 先调用 Resource::onLoad，失败则返回其结果。
         *         ShaderManager::loadShader 返回 nullptr 时返回 T3D_ERR_RES_LOAD_FAILED。
         *         否则返回 init(false, archive) 的结果
         */
        TResult onLoad(Archive *archive) override;

        /**
         * \brief 编译 Shader，按需反射材质参数，并重建 TechniqueInstance
         * \param [in] shouldRefelect : 为 true 时调用 Shader::reflect，再从各 Pass 的顶点、像素、域、壳、几何变体收集参数
         * \param [in] archive : 传给采样器同步；为 nullptr 时不从档案加载纹理
         * \return 对 mShader 调用 compile，失败则返回该错误码。shouldRefelect 为 true 且 reflect 失败时返回 reflect 的错误码，mTechInstances 保持进入函数前的内容。上述均成功时返回 T3D_OK
         * \note mShader 会被解引用。反射时每个变体集合取 getActiveVariant，为空则取集合中第一个；集合或变体为空则跳过。
         *       常量以零填充后 emplace，仅 hasTexture 为 true 的采样器会 emplace；同名键已存在时保留原条目。
         *       随后清空 mTechInstances，为每个非空 Technique 创建 TechniqueInstance，并按生效 LOD 选择当前实例。
         *       若此时 mCurTechnique 仍为空且 Shader::getSupportTechnique 非空，再用它创建一个实例并放入列表。
         *       最后把 mConstantValues 与 mSamplerValues 同步到 TechniqueInstance
         */
        TResult init(bool shouldRefelect, Archive *archive);

        /**
         * \brief 判断 mConstantValues 中是否有同名且字节数等于 sizeof(T) 的常量
         * \tparam [in] T : 用于比较字节数的类型
         * \param [in] name : 常量名称
         * \return 找到且 getDataSize() 等于 sizeof(T) 时返回 true
         */
        template <typename T>
        bool hasValue(const String &name) const
        {
            const auto itr = mConstantValues.find(name);
            return (itr != mConstantValues.end() && sizeof(T) == itr->second->getDataSize());
        }

        /**
         * \brief 判断同名常量的字节数是否为 sizeof(ColorRGBA) 的整数倍
         * \param [in] name : 常量名称
         * \return 找到且 getDataSize() 能被 sizeof(ColorRGBA) 整除时返回 true（含字节数为 0）
         */
        template <>
        bool hasValue<ColorArray>(const String &name) const
        {
            const auto itr = mConstantValues.find(name);
            return (itr != mConstantValues.end() && (itr->second->getDataSize() % sizeof(ColorRGBA) == 0));
        }

        /**
         * \brief 判断同名常量的字节数是否为 sizeof(Vector4) 的整数倍
         * \param [in] name : 常量名称
         * \return 找到且 getDataSize() 能被 sizeof(Vector4) 整除时返回 true（含字节数为 0）
         */
        template <>
        bool hasValue<Vector4Array>(const String &name) const
        {
            const auto itr = mConstantValues.find(name);
            return (itr != mConstantValues.end() && (itr->second->getDataSize() % sizeof(Vector4) == 0));
        }

        /**
         * \brief 判断同名常量的字节数是否为 sizeof(Matrix4) 的整数倍
         * \param [in] name : 常量名称
         * \return 找到且 getDataSize() 能被 sizeof(Matrix4) 整除时返回 true（含字节数为 0）
         */
        template <>
        bool hasValue<Matrix4Array>(const String &name) const
        {
            
            const auto itr = mConstantValues.find(name);
            return (itr != mConstantValues.end() && (itr->second->getDataSize() % sizeof(Matrix4) == 0));
        }
        
        /**
         * \brief 更新同名常量，并同步到 TechniqueInstance
         * \tparam [in] Value_t : 写入值的类型
         * \tparam [in] ShaderSetValue_t : ShaderConstantValue 的写入成员函数指针
         * \tparam [in] TechniqueSetValue_t : TechniqueInstance 的写入成员函数指针
         * \param [in] name : 常量名称
         * \param [in] value : 要写入的值
         * \param [in] setShaderConstantValue : 同名项已存在时，对 ShaderConstantValue 调用
         * \param [in] setTechniqueConstantValue : 对 TechniqueInstance 调用，参数为 name 与 value
         * \note 只更新已存在的同名项。同步每个非空 TechniqueInstance；mTechInstances 为空且 mCurTechnique 非空时只写 mCurTechnique
         */
        template <typename Value_t, typename ShaderSetValue_t, typename TechniqueSetValue_t>
        void setValue(const String &name, const Value_t &value, ShaderSetValue_t setShaderConstantValue, TechniqueSetValue_t setTechniqueConstantValue)
        {
            const auto itr = mConstantValues.find(name);
            if (itr != mConstantValues.end())
            {
                (itr->second->*setShaderConstantValue)(value);
            }

            for (const auto &techInst : mTechInstances)
            {
                if (techInst != nullptr)
                {
                    (techInst.get()->*setTechniqueConstantValue)(name, value);
                }
            }
            if (mTechInstances.empty() && mCurTechnique != nullptr)
            {
                (mCurTechnique->*setTechniqueConstantValue)(name, value);
            }
        }

        /**
         * \brief 从 mConstantValues 读取同名常量
         * \tparam [in] Value_t : 返回值类型；缺失时返回其值初始化结果
         * \tparam [in] SahderGetValue_t : ShaderConstantValue 的读取成员函数指针
         * \param [in] name : 常量名称
         * \param [in] getShaderContantValue : 找到条目时调用的读取函数
         * \return 找到时返回读取结果；否则返回 Value_t{}
         */
        template <typename Value_t, typename SahderGetValue_t>
        Value_t getValue(const String &name, SahderGetValue_t getShaderContantValue) const
        {
            const auto itr = mConstantValues.find(name);
            if (itr != mConstantValues.end())
            {
                return (itr->second->*getShaderContantValue)();
            }
            return Value_t {};
        }

        /**
         * \brief 按常量的数据类型把值写到 TechniqueInstance
         * \param [in] constValue : 常量值，读取其类型、名称与数据，不可为 nullptr
         * \note 处理 DT_FLOAT、DT_FLOAT_ARRAY、DT_BOOL、DT_BOOL_ARRAY、DT_INTEGER、DT_INTEGER_ARRAY、DT_COLOR、DT_COLOR_ARRAY、DT_VECTOR4、DT_VECTOR4_ARRAY、DT_MATRIX4、DT_MATRIX4_ARRAY 与 DT_STRUCT（DT_STRUCT 走 setData）。其它类型不写入。
         *       写入每个非空 TechniqueInstance；mTechInstances 为空且 mCurTechnique 非空时只写 mCurTechnique
         */
        void setShaderConstantValue(ShaderConstantValue *constValue);

        /**
         * \brief 把采样器的纹理 UUID 同步到 TechniqueInstance；UUID 有效且档案非空时加载纹理
         * \param [in] archive : 来源档案；为 nullptr 时不调用 TextureManager::loadTexture
         * \param [in] samplerValue : 采样器值，读取其 UUID 与名称，不可为 nullptr
         * \note 纹理 UUID 为 UUID::INVALID 时直接返回，不同步 TechniqueInstance。
         *       archive 非空时 loadTexture 的结果交给 T3D_ASSERT 要求非空，然后再把 UUID 写到每个非空 TechniqueInstance；
         *       mTechInstances 为空且 mCurTechnique 非空时只写 mCurTechnique
         */
        void setShaderSamplerValue(Archive *archive, ShaderSamplerValue *samplerValue);

        /**
         * \brief 计算当前生效的最大 LOD 上限
         * \return mShader 非空时取 Shader::getMaxLOD，否则取 UINT32_MAX；Agent 单例存在时再与 RenderSettings::maxShaderLOD 取较小值
         */
        uint32_t computeEffectiveMaxLOD() const;
        
    protected:
        /// 采样器名称到 ShaderSamplerValue 的表
        ShaderSamplerValues     mSamplerValues {};
        /// 常量名称到 ShaderConstantValue 的表
        ShaderConstantValues    mConstantValues {};
        /// 关联 Shader 的 UUID，初值为 UUID::INVALID
        UUID                    mShaderUUID {UUID::INVALID};
        /// 已绑定的 Shader，初值为 nullptr
        ShaderPtr               mShader {nullptr};
        /// 由 Shader 的 Technique 创建的实例列表
        TechniqueInstances      mTechInstances {};
        /// 当前选中的 TechniqueInstance，可能为 nullptr
        mutable TechniqueInstancePtr mCurTechnique {nullptr};
        /// 上次按 LOD 同步当前 Technique 时使用的生效上限，初值为 UINT32_MAX
        mutable uint32_t        mLastEffectiveMaxLOD {UINT32_MAX};
        /// 动态混合常量（由 ForwardRenderPipeline 独立于 BlendState 缓存下发到 RHIContext::setBlendConstant）
        ColorRGBA               mBlendConstant {ColorRGBA::WHITE};
    };
}

#include "T3DMaterial.inl"

#endif    /*__T3D_MATERIAL_H__*/
