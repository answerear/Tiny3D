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


#include "T3DBuiltinShaders.h"
#include "T3DBuiltinGuidUtil.h"


namespace Tiny3D
{
    //--------------------------------------------------------------------------

    TResult BuiltinShaders::generate(const String &rootPath, bool reservedTemp)
    {
        TResult ret = T3D_OK;

        do
        {
            BGEN_LOG_INFO("Begin generating shaders (%s) ...", rootPath.c_str());
            
            String tempPath = rootPath + Dir::getNativeSeparator() + "TempShaders";

            // 先删除掉原来的临时文件夹
            Dir::removeDir(tempPath, true);

            // 重新创建临时文件夹
            if (!Dir::makeDir(tempPath))
            {
                BGEN_LOG_ERROR("Create directory %s failed !", tempPath.c_str());
                ret = T3D_ERR_FAIL;
                break;
            }

            // 清理缓存
            mShaders.clear();

            // 生成临时的 shader 文件
            String searchPath = rootPath + Dir::getNativeSeparator() + "shaders";
            ret = generateShader(searchPath, tempPath);

            if (!reservedTemp)
            {
                Dir::removeDir(tempPath, true);
            }

            BGEN_LOG_INFO("Completed generating shaders (%s) !", rootPath.c_str());
        } while (false);
        
        return ret;
    }

    //--------------------------------------------------------------------------

    TResult BuiltinShaders::generateShader(const String &searchPath, const String &outputPath)
    {
        String searchFile = searchPath + Dir::getNativeSeparator() + "*.shader";
        Dir dir;
        bool working = dir.findFile(searchFile);

        while (working)
        {
            if (dir.isDots())
            {
                // . or ..
            }
            else if (dir.isDirectory())
            {
                // directory
                generateShader(dir.getFilePath(), outputPath);
            }
            else
            {
                // file
                const String filePath = dir.getFilePath();
                generateShaderFile(filePath, outputPath);
            }

            working = dir.findNextFile();
        }

        dir.close();

        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult BuiltinShaders::generateShaderFile(const String &filePath, const String &outputPath)
    {
        TResult ret = T3D_OK;

        do
        {
            BGEN_LOG_INFO("Begin compiling shader (%s) ...", filePath.c_str());

            String path, title, ext;
            Dir::parsePath(filePath, path, title, ext);

            // 复用已有 ShaderLab meta（*.shader.meta）里的两个 guid：
            //   1) ShaderLab meta 自身 guid；2) 其引用的已编译 shader 的 guid。
            // 避免重生成导致材质等引用失效。
            String shaderLabMetaName = title + "." + ext + ".meta";
            UUID shaderLabUUID = UUID::INVALID;
            UUID shaderUUID = UUID::INVALID;
            BuiltinGuidUtil::readExistingShaderLabMeta(path, shaderLabMetaName, shaderLabUUID, shaderUUID);
            if (shaderLabUUID == UUID::INVALID)
            {
                shaderLabUUID = UUID::generate();
            }

            // 使用 shader cross compiler 工具生成临时编译生成的 shader 文件
#if defined (T3D_OS_WINDOWS)
            String appPath = Dir::getAppPath() + Dir::getNativeSeparator() + "scc.exe";
#elif defined (T3D_OS_LINUX)
            String appPath = Dir::getAppPath() + Dir::getNativeSeparator() + "scc";
#elif defined (T3D_OS_OSX)
            String appPath = Dir::getAppPath() + Dir::getNativeSeparator() + "scc.app/Contents/MacOS/scc";
#endif
            String cmdLine = filePath + " -t hlsl,glsl,essl,spirv" + " -o " + outputPath;
            // 把旧的 shader guid 传给 scc，让它编译出相同 guid 的 shader，保持引用稳定
            if (shaderUUID != UUID::INVALID)
            {
                cmdLine += " -u " + shaderUUID.toString();
            }

            Process process;
            ret = process.start(appPath, cmdLine);
            if (T3D_FAILED(ret))
            {
                BGEN_LOG_ERROR("Failed to start scc.exe from source file (%s) ! ERROR [%d]", filePath.c_str(), ret);
                break;
            }

            // 等待编译结束
            ret = process.wait();
            if (T3D_FAILED(ret))
            {
                BGEN_LOG_ERROR("Failed to wait process exiting from source file (%s) ! ERROR [%d]", filePath.c_str(), ret);
                break;
            }

            uint32_t exitCode = process.getExitCode();
            if (exitCode != 0)
            {
                // 编译出错了，只能退出
                BGEN_LOG_ERROR("Failed to compile shader (%s) ! ERROR [%d]", filePath.c_str(), exitCode);
                break;
            }

            // 读取编译后的 shader
            ArchivePtr archive = T3D_ARCHIVE_MGR.loadArchive(outputPath, ARCHIVE_TYPE_FS, Archive::AccessMode::kRead);
            T3D_ASSERT(archive != nullptr);
            String filename = title + "." + Resource::EXT_SHADER;
            ShaderPtr shader = T3D_SHADER_MGR.loadShader(archive, filename);
            T3D_ASSERT(shader != nullptr);

            // 给 shader 生成 meta 文件
            MetaShaderPtr meta = MetaShader::create(shader->getUUID());
            String metaName = filename + ".meta";
            archive = T3D_ARCHIVE_MGR.loadArchive(outputPath, ARCHIVE_TYPE_FS, Archive::AccessMode::kTruncate);
            ret = archive->write(metaName,
                [](DataStream &stream, const String &filename, void *userData)
                {
                    MetaShader *meta = static_cast<MetaShader *>(userData);
                    return T3D_SERIALIZER_MGR.serialize(stream, meta);
                },
                meta.get());
            if (T3D_FAILED(ret))
            {
                BGEN_LOG_ERROR("Failed to generate shader meta file (%s) ! ERROR [%d]", metaName.c_str(), ret);
            }

            // 给 shader lab 的 shader 生成 meta 文件（guid 已在前面从旧 meta 复用）
            metaName = shaderLabMetaName;
            MetaShaderLabPtr metaShaderLab = MetaShaderLab::create(shaderLabUUID, shader->getUUID());
            archive = T3D_ARCHIVE_MGR.loadArchive(path, ARCHIVE_TYPE_FS, Archive::AccessMode::kTruncate);
            T3D_ASSERT(archive != nullptr);
            ret = archive->write(metaName,
                [](DataStream &stream, const String &filename, void *userData)
                {
                    MetaShaderLab *meta = static_cast<MetaShaderLab *>(userData);
                    return T3D_SERIALIZER_MGR.serialize(stream, meta);
                },
                metaShaderLab.get());
            if (T3D_FAILED(ret))
            {
                BGEN_LOG_ERROR("Failed to generate shader lab meta file (%s) ! ERROR [%d]", metaName.c_str(), ret);
            }

            // mShaders.emplace(filename, shader);
            mShaders.emplace(filename, ShaderData(metaShaderLab->getUUID(), shader));

            BGEN_LOG_INFO("Completed compiling shader (%s) !", path.c_str());
        } while (false);

        return ret;
    }

    //--------------------------------------------------------------------------
}
