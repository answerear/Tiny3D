#!/usr/bin/env python3
"""Tiny3D Samples Shader Cross-Compilation & C++ Embedding Generator.

Reads shaders.json, invokes `scc -N` per target in clean isolated temporary
directories, validates generated text and SPIR-V binaries (full header,
alignment, instruction stream, execution model, and OpEntryPoint), and emits
deterministic C++ embedded headers.
"""

from __future__ import annotations

import argparse
from concurrent.futures import ThreadPoolExecutor, as_completed
import dataclasses
import difflib
import fnmatch
import hashlib
import json
import os
from pathlib import Path
import platform
import re
import shutil
import struct
import subprocess
import sys
import tempfile
from typing import Any, Dict, Iterable, List, Optional, Sequence, Set, Tuple

GENERATOR_VERSION = "1.0.0"

SUPPORTED_TARGETS = ("hlsl", "glsl", "essl", "spirv", "msl_macos", "msl_ios")
SUPPORTED_STAGES = ("vertex", "fragment", "compute", "geometry", "hull", "domain")

SPIRV_MAGIC = 0x07230203
SPIRV_OP_ENTRY_POINT = 15
STAGE_TO_SPIRV_EXECUTION_MODEL = {
    "vertex": 0,    # Vertex
    "hull": 1,      # TessellationControl
    "domain": 2,    # TessellationEvaluation
    "geometry": 3,  # Geometry
    "fragment": 4,  # Fragment
    "compute": 5,   # GLCompute
}

MIT_LICENSE_HEADER = """\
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
"""


class GeneratorError(Exception):
    """Raised when manifest validation, compilation, or output verification fails."""


@dataclasses.dataclass(frozen=True)
class OutputGroup:
    id: str
    sample: str
    output_dir: str
    file_prefix: str
    linkage: str  # "extern" or "internal"
    namespace: str
    managed_pattern: str
    ignored_legacy_files: Tuple[str, ...]
    target_paths: Dict[str, str]


@dataclasses.dataclass(frozen=True)
class CompileJob:
    index: int
    output_id: str
    sample: str
    shader_id: str
    variant_name: str
    source_rel: str
    stage: str
    entry: str
    target: str
    kind: str  # "text" or "spirv"
    symbol: str
    defines: Tuple[str, ...]
    optimize_level: int
    debug_info: bool
    version: str
    include_dirs: Tuple[str, ...]
    extra_args: Tuple[str, ...]
    keyword: str
    unverified_reason: str


@dataclasses.dataclass
class CompiledArtifact:
    job: CompileJob
    payload: bytes
    from_cache: bool


def to_posix_rel(path: Path, root: Path) -> str:
    return path.resolve().relative_to(root.resolve()).as_posix()


def strip_c_comments(text: str) -> str:
    """Remove // and /* ... */ comments while preserving line count."""
    pattern = re.compile(r"//[^\n]*|/\*.*?\*/", re.S)

    def _repl(match: re.Match[str]) -> str:
        s = match.group(0)
        return "\n" * s.count("\n")

    return pattern.sub(_repl, text)


def parse_source_pragmas(source_text: str) -> Dict[str, str]:
    """Parse `#pragma <stage> <entry>` declarations from HLSL source."""
    cleaned = strip_c_comments(source_text)
    entries: Dict[str, str] = {}
    for line in cleaned.splitlines():
        m = re.match(r"^\s*#\s*pragma\s+(\w+)\s+(\w+)", line)
        if not m:
            continue
        opt, val = m.group(1), m.group(2)
        if opt in SUPPORTED_STAGES:
            entries[opt] = val
    return entries


def collect_include_dependencies(
    source_path: Path,
    include_dirs: Sequence[Path],
    repo_root: Path,
) -> Tuple[List[Path], bool]:
    """Recursively resolve #include directives.

    Returns (resolved_files, all_resolved). If any #include cannot be located,
    `all_resolved` is False so incremental caching will force recompilation.
    """
    visited: Set[Path] = set()
    ordered: List[Path] = []
    all_resolved = True

    include_re = re.compile(r'^\s*#\s*include\s*([<"])([^>"]+)[>"]')

    def _walk(cur_path: Path) -> None:
        nonlocal all_resolved
        resolved = cur_path.resolve()
        if resolved in visited:
            return
        visited.add(resolved)
        ordered.append(resolved)

        try:
            content = resolved.read_text(encoding="utf-8", errors="replace")
        except OSError:
            all_resolved = False
            return

        cleaned = strip_c_comments(content)
        for line in cleaned.splitlines():
            m = include_re.match(line)
            if not m:
                continue
            inc_name = m.group(2).strip()
            candidates: List[Path] = [resolved.parent / inc_name]
            for inc_dir in include_dirs:
                candidates.append(inc_dir / inc_name)
            candidates.append(repo_root / inc_name)

            found: Optional[Path] = None
            for cand in candidates:
                if cand.is_file():
                    found = cand
                    break

            if found is None:
                all_resolved = False
            else:
                _walk(found)

    _walk(source_path)
    return ordered, all_resolved


def sha256_file(path: Path) -> str:
    h = hashlib.sha256()
    with path.open("rb") as f:
        while True:
            chunk = f.read(65536)
            if not chunk:
                break
            h.update(chunk)
    return h.hexdigest()


def discover_scc(repo_root: Path, explicit_scc: Optional[str]) -> Path:
    if explicit_scc:
        p = Path(explicit_scc)
        if not p.is_absolute():
            p = (Path.cwd() / p).resolve()
        if not p.is_file():
            raise GeneratorError(f"Specified scc executable not found: {p}")
        return p

    env_scc = os.environ.get("TINY3D_SCC")
    if env_scc:
        p = Path(env_scc)
        if p.is_file():
            return p.resolve()

    sys_name = platform.system()
    exe = "scc.exe" if sys_name == "Windows" else "scc"
    os_dir = {"Windows": "Windows", "Darwin": "OSX", "Linux": "Linux"}.get(sys_name, sys_name)

    candidates = [
        repo_root / "source" / "bin" / os_dir / "Release" / exe,
        repo_root / "source" / "bin" / os_dir / "Debug" / exe,
        repo_root / "source" / "bin" / os_dir / exe,
    ]
    existing = [c for c in candidates if c.is_file()]
    if existing:
        # Prefer the most recently built binary if both Debug and Release exist
        existing.sort(key=lambda p: p.stat().st_mtime, reverse=True)
        return existing[0].resolve()

    in_path = shutil.which(exe)
    if in_path:
        return Path(in_path).resolve()

    searched = ", ".join(str(c) for c in candidates)
    raise GeneratorError(
        f"Cannot locate `scc` executable. Searched: {searched} and PATH. "
        f"Build ShaderCrossCompiler first or pass --scc <path>."
    )


def compute_tool_fingerprint(scc_path: Path) -> Tuple[str, str]:
    """Compute a deterministic fingerprint of scc and its core companion libs."""
    h = hashlib.sha256()
    h.update(GENERATOR_VERSION.encode("utf-8"))
    h.update(sha256_file(scc_path).encode("ascii"))

    scc_dir = scc_path.parent
    companion_names = (
        "HLSLCross.dll",
        "libHLSLCross.dylib",
        "libHLSLCross.so",
        "dxcompiler.dll",
        "libdxcompiler.dylib",
        "libdxcompiler.so",
        "T3DCoreEditor.dll",
        "libT3DCoreEditor.dylib",
        "libT3DCoreEditor.so",
    )
    for cname in companion_names:
        cpath = scc_dir / cname
        if cpath.is_file():
            h.update(cname.encode("utf-8"))
            h.update(sha256_file(cpath).encode("ascii"))

    version_str = "unknown"
    try:
        res = subprocess.run(
            [str(scc_path), "-v"],
            cwd=str(scc_dir),
            capture_output=True,
            text=True,
            timeout=15,
        )
        out = (res.stdout or "") + "\n" + (res.stderr or "")
        for line in out.splitlines():
            if "Shader Cross Compiler Version" in line:
                version_str = line.strip()
                break
        h.update(version_str.encode("utf-8"))
    except Exception:
        pass

    return h.hexdigest(), version_str


def validate_spirv_binary(data: bytes, expected_stage: str, expected_entry: str) -> None:
    """Validate SPIR-V binary: full 5-word header, 4-byte alignment, instruction
    stream integrity, ExecutionModel, and OpEntryPoint entry name."""
    if len(data) < 20:
        raise GeneratorError(f"SPIR-V binary too small ({len(data)} bytes < 20-byte header)")
    if len(data) % 4 != 0:
        raise GeneratorError(f"SPIR-V binary size ({len(data)}) is not 4-byte aligned")

    word_count = len(data) // 4
    words = struct.unpack(f"<{word_count}I", data)
    magic, version, _generator, bound, schema = words[:5]

    if magic != SPIRV_MAGIC:
        raise GeneratorError(f"Invalid SPIR-V magic: 0x{magic:08x} (expected 0x{SPIRV_MAGIC:08x})")
    if (version & 0xFF0000FF) != 0 or ((version >> 16) & 0xFF) < 1:
        raise GeneratorError(f"Invalid SPIR-V version word: 0x{version:08x}")
    if bound == 0:
        raise GeneratorError("Invalid SPIR-V header: ID bound is 0")
    if schema != 0:
        raise GeneratorError(f"Invalid SPIR-V header: schema is {schema} (expected 0)")

    expected_exec_model = STAGE_TO_SPIRV_EXECUTION_MODEL.get(expected_stage)
    entry_points: List[Tuple[int, str]] = []

    idx = 5
    while idx < word_count:
        instr = words[idx]
        icount = instr >> 16
        opcode = instr & 0xFFFF
        if icount < 1:
            raise GeneratorError(f"Corrupt SPIR-V instruction at word {idx}: word count is 0")
        if idx + icount > word_count:
            raise GeneratorError(
                f"Truncated SPIR-V instruction at word {idx}: needs {icount} words, "
                f"only {word_count - idx} remaining"
            )

        if opcode == SPIRV_OP_ENTRY_POINT:
            if icount < 4:
                raise GeneratorError(f"Malformed OpEntryPoint at word {idx}: word count {icount} < 4")
            exec_model = words[idx + 1]
            # Words idx+3 .. idx+icount-1 begin with null-terminated UTF-8 entry name
            name_bytes = bytearray()
            found_nul = False
            for w in words[idx + 3 : idx + icount]:
                for shift in (0, 8, 16, 24):
                    b = (w >> shift) & 0xFF
                    if b == 0:
                        found_nul = True
                        break
                    name_bytes.append(b)
                if found_nul:
                    break
            if not found_nul or len(name_bytes) == 0:
                raise GeneratorError(f"Malformed OpEntryPoint name at word {idx}")
            try:
                ep_name = name_bytes.decode("utf-8")
            except UnicodeDecodeError as exc:
                raise GeneratorError(f"Non-UTF-8 OpEntryPoint name at word {idx}: {exc}") from exc
            entry_points.append((exec_model, ep_name))

        idx += icount

    if not entry_points:
        raise GeneratorError("SPIR-V binary contains no OpEntryPoint instruction")

    matched = any(
        em == expected_exec_model and ep == expected_entry
        for em, ep in entry_points
    )
    if not matched:
        raise GeneratorError(
            f"SPIR-V OpEntryPoint mismatch: expected (exec_model={expected_exec_model}, "
            f"entry='{expected_entry}'), found {entry_points}"
        )


def validate_text_artifact(
    data: bytes,
    target: str,
    expected_version: str,
) -> str:
    if len(data) == 0:
        raise GeneratorError(f"Generated {target} shader is empty")
    if b"\x00" in data:
        raise GeneratorError(f"Generated {target} text shader contains NUL byte")

    try:
        text = data.decode("utf-8")
    except UnicodeDecodeError as exc:
        raise GeneratorError(f"Generated {target} shader is not valid UTF-8: {exc}") from exc

    text = text.replace("\r\n", "\n")
    stripped = text.strip()
    if not stripped:
        raise GeneratorError(f"Generated {target} shader is blank")

    if target in ("glsl", "essl"):
        first_line = stripped.splitlines()[0].strip()
        if not first_line.startswith("#version "):
            raise GeneratorError(
                f"Generated {target} shader does not start with '#version ': got {first_line!r}"
            )
        if target == "essl" and not first_line.endswith(" es"):
            raise GeneratorError(
                f"Generated essl shader missing 'es' profile in version line: {first_line!r}"
            )
        if expected_version:
            expected_num = expected_version.strip()
            m = re.match(r"^#version\s+(\d+)", first_line)
            if not m or m.group(1) != expected_num:
                raise GeneratorError(
                    f"Generated {target} version mismatch: expected {expected_num}, got {first_line!r}"
                )
    elif target in ("msl_macos", "msl_ios"):
        if "#include <metal_stdlib>" not in text:
            raise GeneratorError(f"Generated {target} shader missing '#include <metal_stdlib>'")
        if not re.search(r"\bmain0\s*\(", text):
            raise GeneratorError(f"Generated {target} shader missing expected entry 'main0('")
    elif target == "hlsl":
        if not re.search(r"\bmain\s*\(", text):
            raise GeneratorError("Generated hlsl shader missing expected entry 'main('")

    return text


def format_text_constant(symbol: str, text: str, linkage: str) -> str:
    """Format generated shader text as a C++ string literal constant."""
    normalized = text.replace("\r\n", "\n")
    lines = normalized.split("\n")
    # Preserve trailing extra blank line (e.g. GLSL/ESSL end with "}\n\n")
    if lines and lines[-1] == "":
        lines = lines[:-1]

    if linkage == "extern":
        decl = f"const char *{symbol} ="
    elif linkage == "internal":
        decl = f"static const char {symbol}[] ="
    else:
        raise GeneratorError(f"Unsupported linkage mode: {linkage}")

    out_lines = [decl]
    for i, line in enumerate(lines):
        esc = line.replace("\\", "\\\\").replace('"', '\\"').replace("\t", "\\t")
        tail = '\\n";' if i == len(lines) - 1 else '\\n"'
        out_lines.append(f'    "{esc}{tail}')
    return "\n".join(out_lines)


def format_spirv_constant(symbol: str, data: bytes, linkage: str) -> str:
    """Format generated SPIR-V binary as an alignas(4) byte array + explicit size."""
    if linkage == "extern":
        header = f"alignas(4) extern const unsigned char {symbol}[] = {{"
        size_line = f"extern const size_t {symbol}_SIZE = sizeof({symbol});"
    elif linkage == "internal":
        header = f"alignas(4) static const unsigned char {symbol}[] = {{"
        size_line = f"static constexpr size_t {symbol}_SIZE = sizeof({symbol});"
    else:
        raise GeneratorError(f"Unsupported linkage mode: {linkage}")

    rows = [header]
    total = len(data)
    for offset in range(0, total, 16):
        chunk = data[offset : offset + 16]
        cells = ", ".join(f"0x{b:02x}" for b in chunk)
        comma = "," if offset + 16 < total else ""
        rows.append(f"    {cells}{comma}")
    rows.append("};")
    rows.append(size_line)
    return "\n".join(rows)


def render_header(
    group: OutputGroup,
    target: str,
    kind: str,
    artifacts: Sequence[CompiledArtifact],
    manifest_rel: str,
) -> str:
    regen_cmd = (
        f"python source/Tools/SampleShaderEmbedder/generate_sample_shaders.py "
        f"--sample {group.sample} --target {target}"
    )

    parts: List[str] = [
        MIT_LICENSE_HEADER.rstrip("\n"),
        "",
        "// =============================================================================",
        "// DO NOT EDIT THIS FILE DIRECTLY!",
        "// Auto-generated by: source/Tools/SampleShaderEmbedder/generate_sample_shaders.py",
        f"// Manifest:          {manifest_rel}",
        f"// Output group:      {group.id} (sample={group.sample})",
        f"// Target backend:    {target}",
        f"// Regenerate cmd:    {regen_cmd}",
        "// =============================================================================",
        "",
        "#pragma once",
    ]

    if kind == "spirv":
        parts.append("")
        parts.append("#include <cstddef>")

    ns_parts: List[str] = [p for p in group.namespace.split("::") if p] if group.namespace else []
    if ns_parts:
        parts.append("")
        for ns in ns_parts:
            parts.append(f"namespace {ns}")
            parts.append("{")

    for art in artifacts:
        job = art.job
        meta = [
            f"id={job.shader_id}",
            f"source={job.source_rel}",
            f"stage={job.stage}",
            f"entry={job.entry}",
        ]
        if job.variant_name:
            meta.append(f"variant={job.variant_name}")
        if job.version:
            meta.append(f"version={job.version}")
        if job.defines:
            meta.append(f"defines={','.join(job.defines)}")

        parts.append("")
        parts.append(f"// {' | '.join(meta)}")
        if kind == "text":
            text = art.payload.decode("utf-8").replace("\r\n", "\n")
            parts.append(format_text_constant(job.symbol, text, group.linkage))
        else:
            parts.append(format_spirv_constant(job.symbol, art.payload, group.linkage))

    if ns_parts:
        parts.append("")
        for ns in reversed(ns_parts):
            parts.append(f"}} // namespace {ns}")

    parts.append("")
    return "\n".join(parts)


def load_manifest(
    manifest_path: Path,
    repo_root: Path,
) -> Tuple[
    Dict[str, Any],
    Dict[str, OutputGroup],
    List[CompileJob],
    List[Tuple[str, str, str, str, str]],  # (sample, shader_id, target, status, reason)
]:
    try:
        raw = json.loads(manifest_path.read_text(encoding="utf-8"))
    except Exception as exc:
        raise GeneratorError(f"Failed to read manifest {manifest_path}: {exc}") from exc

    if raw.get("schemaVersion") != 1:
        raise GeneratorError(f"Unsupported manifest schemaVersion: {raw.get('schemaVersion')}")

    target_defaults: Dict[str, Any] = raw.get("targetDefaults", {})
    for tgt in SUPPORTED_TARGETS:
        if tgt not in target_defaults:
            raise GeneratorError(f"Manifest targetDefaults missing required target '{tgt}'")

    global_includes: List[str] = list(raw.get("includeDirs", []))
    default_args: Dict[str, Any] = raw.get("defaultCompileArgs", {})

    groups: Dict[str, OutputGroup] = {}
    for g in raw.get("outputs", []):
        gid = g["id"]
        if gid in groups:
            raise GeneratorError(f"Duplicate output group id '{gid}' in manifest")
        output_dir = g["outputDir"].replace("\\", "/").rstrip("/")
        file_prefix = g["filePrefix"]
        linkage = g.get("linkage", "extern")
        if linkage not in ("extern", "internal"):
            raise GeneratorError(f"Output group '{gid}' has invalid linkage '{linkage}'")

        explicit_targets = g.get("targets", {})
        target_paths: Dict[str, str] = {}
        for tgt in SUPPORTED_TARGETS:
            if tgt in explicit_targets:
                target_paths[tgt] = explicit_targets[tgt].replace("\\", "/")
            else:
                suffix = target_defaults[tgt]["suffix"]
                target_paths[tgt] = f"{output_dir}/{file_prefix}{suffix}"

        groups[gid] = OutputGroup(
            id=gid,
            sample=g.get("sample", gid),
            output_dir=output_dir,
            file_prefix=file_prefix,
            linkage=linkage,
            namespace=g.get("namespace", ""),
            managed_pattern=g.get("managedPattern", f"{file_prefix}_*.h"),
            ignored_legacy_files=tuple(g.get("ignoredLegacyFiles", ())),
            target_paths=target_paths,
        )

    jobs: List[CompileJob] = []
    exceptions_report: List[Tuple[str, str, str, str, str]] = []
    seen_symbols: Dict[Tuple[str, str], str] = {}
    seen_job_keys: Set[Tuple[str, str, str, str]] = set()
    pragma_cache: Dict[str, Dict[str, str]] = {}

    for entry in raw.get("shaders", []):
        output_id = entry["output"]
        if output_id not in groups:
            raise GeneratorError(f"Shader '{entry.get('id')}' references unknown output '{output_id}'")
        group = groups[output_id]

        sample = entry.get("sample", group.sample)
        shader_id = entry["id"]
        source_rel = entry["source"].replace("\\", "/")
        stage = entry["stage"]
        entry_point = entry["entry"]

        if stage not in SUPPORTED_STAGES:
            raise GeneratorError(f"Shader '{shader_id}' has unsupported stage '{stage}'")

        source_abs = repo_root / source_rel
        if not source_abs.is_file():
            raise GeneratorError(f"Shader '{shader_id}' source file not found: {source_rel}")

        # Cross-validate stage & entry against source #pragma
        if source_rel not in pragma_cache:
            pragma_cache[source_rel] = parse_source_pragmas(source_abs.read_text(encoding="utf-8"))
        pragmas = pragma_cache[source_rel]
        if stage not in pragmas:
            raise GeneratorError(
                f"Shader '{shader_id}' ({source_rel}): missing `#pragma {stage} {entry_point}` in source"
            )
        if pragmas[stage] != entry_point:
            raise GeneratorError(
                f"Shader '{shader_id}' ({source_rel}): manifest entry '{entry_point}' does not match "
                f"source `#pragma {stage} {pragmas[stage]}`"
            )

        base_symbol = entry["symbol"]
        base_target_symbols: Dict[str, str] = dict(entry.get("targetSymbols", {}))
        base_targets: List[str] = list(entry.get("targets", []))
        base_defines: List[str] = list(entry.get("defines", []))
        base_compile_args: Dict[str, Any] = dict(default_args)
        base_compile_args.update(entry.get("compileArgs", {}))
        base_overrides: Dict[str, Any] = dict(entry.get("targetOverrides", {}))
        exceptions: Dict[str, Any] = dict(entry.get("exceptions", {}))

        # Record exceptions
        for exc_tgt, exc_info in exceptions.items():
            if exc_tgt not in SUPPORTED_TARGETS:
                raise GeneratorError(f"Shader '{shader_id}' exception references unknown target '{exc_tgt}'")
            status = exc_info.get("status", "")
            reason = exc_info.get("reason", "")
            if status not in ("unsupported", "unverified"):
                raise GeneratorError(
                    f"Shader '{shader_id}' exception for '{exc_tgt}' has invalid status '{status}' "
                    f"(must be 'unsupported' or 'unverified')"
                )
            if status == "unsupported" and exc_tgt in base_targets:
                raise GeneratorError(
                    f"Shader '{shader_id}' marks target '{exc_tgt}' as unsupported, "
                    f"but it is also listed in targets"
                )
            exceptions_report.append((sample, shader_id, exc_tgt, status, reason))

        variants_cfg = entry.get("variants")
        if not variants_cfg:
            variants_cfg = [{"name": "", "defines": [], "symbolSuffix": ""}]

        for var in variants_cfg:
            var_name = var.get("name", "")
            var_defines = list(var.get("defines", []))
            var_sym_suffix = var.get("symbolSuffix", "")
            var_target_symbols = dict(var.get("targetSymbols", {}))
            var_targets = list(var.get("targets", base_targets))
            var_overrides = dict(base_overrides)
            for k, v in var.get("targetOverrides", {}).items():
                merged_ov = dict(var_overrides.get(k, {}))
                merged_ov.update(v)
                var_overrides[k] = merged_ov

            for tgt in var_targets:
                if tgt not in SUPPORTED_TARGETS:
                    raise GeneratorError(f"Shader '{shader_id}' specifies unknown target '{tgt}'")

                tgt_def = target_defaults[tgt]
                tgt_ov = var_overrides.get(tgt, {})

                if tgt in var_target_symbols:
                    symbol = var_target_symbols[tgt]
                elif tgt in base_target_symbols:
                    symbol = base_target_symbols[tgt] + var_sym_suffix
                else:
                    default_sym_suffix = tgt_def.get("symbolSuffix", "")
                    symbol = base_symbol + var_sym_suffix + default_sym_suffix

                sym_key = (output_id, tgt, symbol)
                if sym_key in seen_symbols:
                    raise GeneratorError(
                        f"Duplicate C++ symbol '{symbol}' in output '{output_id}' target '{tgt}' "
                        f"(shaders '{seen_symbols[sym_key]}' and '{shader_id}')"
                    )
                seen_symbols[sym_key] = shader_id

                job_key = (output_id, shader_id, var_name, tgt)
                if job_key in seen_job_keys:
                    raise GeneratorError(f"Duplicate job key in manifest: {job_key}")
                seen_job_keys.add(job_key)

                # Merge defines in deterministic order (target defaults -> shader -> variant -> target override)
                defines_list: List[str] = []
                for d in (
                    list(tgt_def.get("defines", []))
                    + base_defines
                    + var_defines
                    + list(tgt_ov.get("defines", []))
                ):
                    if d not in defines_list:
                        defines_list.append(d)

                opt_level = int(tgt_ov.get("optimizeLevel", base_compile_args.get("optimizeLevel", 0)))
                debug_info = bool(tgt_ov.get("debugInfo", base_compile_args.get("debugInfo", False)))
                version = str(tgt_ov.get("version", base_compile_args.get("version", ""))).strip()

                inc_dirs: List[str] = []
                for inc in (
                    global_includes
                    + list(base_compile_args.get("includeDirs", []))
                    + list(tgt_ov.get("includeDirs", []))
                ):
                    norm_inc = inc.replace("\\", "/").rstrip("/")
                    if norm_inc not in inc_dirs:
                        inc_dirs.append(norm_inc)

                extra_args = tuple(
                    list(base_compile_args.get("extraArgs", []))
                    + list(tgt_ov.get("extraArgs", []))
                )
                keyword = str(var.get("keyword", entry.get("keyword", ""))).strip()

                unverified_reason = ""
                if tgt in exceptions and exceptions[tgt].get("status") == "unverified":
                    unverified_reason = exceptions[tgt].get("reason", "")

                jobs.append(
                    CompileJob(
                        index=len(jobs),
                        output_id=output_id,
                        sample=sample,
                        shader_id=shader_id,
                        variant_name=var_name,
                        source_rel=source_rel,
                        stage=stage,
                        entry=entry_point,
                        target=tgt,
                        kind=tgt_def["kind"],
                        symbol=symbol,
                        defines=tuple(defines_list),
                        optimize_level=opt_level,
                        debug_info=debug_info,
                        version=version,
                        include_dirs=tuple(inc_dirs),
                        extra_args=extra_args,
                        keyword=keyword,
                        unverified_reason=unverified_reason,
                    )
                )

    return raw, groups, jobs, exceptions_report


def compute_job_cache_key(
    job: CompileJob,
    repo_root: Path,
    tool_fingerprint: str,
) -> Optional[str]:
    """Compute SHA-256 cache key covering tool, args, source, and all recursive includes.
    Returns None if any dependency cannot be determined (forces recompilation)."""
    source_abs = repo_root / job.source_rel
    inc_paths = [repo_root / d for d in job.include_dirs]
    deps, all_resolved = collect_include_dependencies(source_abs, inc_paths, repo_root)
    if not all_resolved:
        return None

    h = hashlib.sha256()
    h.update(tool_fingerprint.encode("ascii"))
    meta = {
        "target": job.target,
        "stage": job.stage,
        "entry": job.entry,
        "defines": list(job.defines),
        "optimizeLevel": job.optimize_level,
        "debugInfo": job.debug_info,
        "version": job.version,
        "extraArgs": list(job.extra_args),
        "keyword": job.keyword,
    }
    h.update(json.dumps(meta, sort_keys=True).encode("utf-8"))
    for dep in deps:
        try:
            rel = to_posix_rel(dep, repo_root)
        except ValueError:
            rel = str(dep)
        h.update(rel.encode("utf-8"))
        h.update(sha256_file(dep).encode("ascii"))
    return h.hexdigest()


def run_single_job(
    job: CompileJob,
    scc_path: Path,
    repo_root: Path,
    tmp_root: Path,
    cache_dir: Optional[Path],
    tool_fingerprint: str,
    use_cache: bool,
    verbose: bool,
) -> CompiledArtifact:
    cache_key: Optional[str] = None
    cache_file: Optional[Path] = None

    if use_cache and cache_dir is not None:
        cache_key = compute_job_cache_key(job, repo_root, tool_fingerprint)
        if cache_key is not None:
            cache_file = cache_dir / f"{cache_key}.bin"
            if cache_file.is_file():
                cached_data = cache_file.read_bytes()
                try:
                    if job.kind == "spirv":
                        validate_spirv_binary(cached_data, job.stage, job.entry)
                    else:
                        validate_text_artifact(cached_data, job.target, job.version)
                    return CompiledArtifact(job=job, payload=cached_data, from_cache=True)
                except GeneratorError:
                    # Corrupt cache entry -> fall through and recompile
                    pass

    # Clean isolated per-job temp output directory
    safe_id = re.sub(r"[^A-Za-z0-9_]", "_", f"{job.shader_id}_{job.variant_name}" if job.variant_name else job.shader_id)
    base_name = f"j{job.index:04d}_{safe_id}"
    job_out_dir = tmp_root / f"job_{job.index:04d}_{job.target}"
    job_out_dir.mkdir(parents=True, exist_ok=True)

    source_abs = (repo_root / job.source_rel).resolve()

    cmd: List[str] = [
        str(scc_path),
        str(source_abs),
        "-t",
        job.target,
        "-o",
        str(job_out_dir),
        "-n",
        base_name,
        "-N",
        f"-O{job.optimize_level}",
    ]
    if job.debug_info:
        cmd.append("-d")
    if job.version:
        cmd.extend(["-m", job.version])

    existing_inc_dirs = [(repo_root / d).resolve() for d in job.include_dirs if (repo_root / d).is_dir()]
    if len(existing_inc_dirs) > 1:
        raise GeneratorError(
            f"Job {job.shader_id} ({job.target}) requires multiple existing includeDirs "
            f"{existing_inc_dirs}, but scc `-i` currently supports only one include directory."
        )
    if len(existing_inc_dirs) == 1:
        cmd.extend(["-i", str(existing_inc_dirs[0])])

    for define in job.defines:
        cmd.extend(["-D", define])
    cmd.extend(job.extra_args)

    if verbose:
        print(f"  [scc] {' '.join(cmd)}")

    res = subprocess.run(
        cmd,
        cwd=str(scc_path.parent),
        capture_output=True,
        text=True,
    )

    combined_diag = "\n".join(p for p in (res.stdout.strip(), res.stderr.strip()) if p)

    if res.returncode != 0:
        raise GeneratorError(
            f"scc failed (rc={res.returncode}) for {job.output_id}:{job.shader_id}"
            f"{('[' + job.variant_name + ']') if job.variant_name else ''} target={job.target}\n"
            f"  source: {job.source_rel}\n"
            f"  diag:\n{combined_diag}"
        )

    for err_marker in ("Compile failed !", "Shader compile error:"):
        if err_marker in combined_diag:
            raise GeneratorError(
                f"scc reported error diagnostic for {job.output_id}:{job.shader_id} target={job.target}:\n"
                f"{combined_diag}"
            )

    if job.keyword:
        expected_name = f"{base_name}_{job.keyword}_{job.stage}.{job.target}"
    else:
        expected_name = f"{base_name}_{job.stage}.{job.target}"
    out_file = job_out_dir / expected_name

    if not out_file.is_file():
        produced = sorted(p.name for p in job_out_dir.iterdir())
        raise GeneratorError(
            f"Expected scc output '{expected_name}' not found for {job.shader_id} ({job.target}). "
            f"Produced files: {produced}\nDiag:\n{combined_diag}"
        )

    data = out_file.read_bytes()
    if job.kind == "spirv":
        validate_spirv_binary(data, job.stage, job.entry)
    else:
        text = validate_text_artifact(data, job.target, job.version)
        data = text.encode("utf-8")

    if cache_file is not None and cache_dir is not None:
        cache_dir.mkdir(parents=True, exist_ok=True)
        tmp_cache = cache_dir / f".tmp_{os.getpid()}_{job.index}_{cache_key}.bin"
        tmp_cache.write_bytes(data)
        os.replace(tmp_cache, cache_file)

    return CompiledArtifact(job=job, payload=data, from_cache=False)


def write_file_atomic(path: Path, content: str) -> bool:
    """Write UTF-8 LF text only if changed. Returns True if file was updated."""
    new_bytes = content.encode("utf-8")
    if path.is_file():
        old_bytes = path.read_bytes()
        if old_bytes == new_bytes:
            return False

    path.parent.mkdir(parents=True, exist_ok=True)
    tmp_path = path.parent / f".{path.name}.tmp.{os.getpid()}"
    try:
        tmp_path.write_bytes(new_bytes)
        os.replace(tmp_path, path)
    finally:
        if tmp_path.exists():
            tmp_path.unlink(missing_ok=True)
    return True


def find_extra_files(
    groups_to_check: Sequence[OutputGroup],
    expected_paths_by_dir: Dict[str, Set[str]],
    repo_root: Path,
) -> Tuple[List[str], List[Tuple[str, str]]]:
    """Detect untracked extra generated headers under managed output directories.
    Returns (extra_files, ignored_legacy_notes)."""
    extras: List[str] = []
    legacy_notes: List[Tuple[str, str]] = []
    checked_dirs: Set[Tuple[str, str]] = set()

    for group in groups_to_check:
        key = (group.output_dir, group.managed_pattern)
        if key in checked_dirs:
            continue
        checked_dirs.add(key)

        dir_abs = repo_root / group.output_dir
        if not dir_abs.is_dir():
            continue

        expected_names = expected_paths_by_dir.get(group.output_dir, set())
        ignored_set = set(group.ignored_legacy_files)

        for entry in sorted(dir_abs.iterdir()):
            if not entry.is_file():
                continue
            if not fnmatch.fnmatch(entry.name, group.managed_pattern):
                continue
            if entry.name in expected_names:
                continue
            rel = f"{group.output_dir}/{entry.name}"
            if entry.name in ignored_set:
                legacy_notes.append((group.id, rel))
            else:
                extras.append(rel)

    return extras, legacy_notes


def build_arg_parser() -> argparse.ArgumentParser:
    p = argparse.ArgumentParser(
        description="Generate or verify Tiny3D sample embedded shader C++ headers via scc."
    )
    p.add_argument("--all", action="store_true", help="Generate all shaders defined in the manifest.")
    p.add_argument(
        "--sample",
        action="append",
        dest="samples",
        default=[],
        help="Filter by sample / output group name (repeatable, e.g. --sample Common --sample ReadbackApp).",
    )
    p.add_argument(
        "--target",
        action="append",
        dest="targets",
        default=[],
        choices=SUPPORTED_TARGETS,
        help="Filter by target backend (repeatable, e.g. --target glsl --target msl_macos).",
    )
    p.add_argument(
        "--verify",
        action="store_true",
        help="Recompile from authoritative sources to a temp dir and verify workspace headers without modifying files.",
    )
    p.add_argument(
        "--manifest",
        default=None,
        help="Path to shaders.json manifest (default: shaders.json next to this script).",
    )
    p.add_argument(
        "--scc",
        default=None,
        help="Path to scc executable (auto-detected from source/bin or TINY3D_SCC if omitted).",
    )
    p.add_argument(
        "--no-cache",
        action="store_true",
        help="Disable incremental cache and force recompilation of all selected jobs.",
    )
    p.add_argument(
        "-j",
        "--jobs",
        type=int,
        default=min(4, max(1, os.cpu_count() or 1)),
        help="Max concurrent scc invocations (default: up to 4).",
    )
    p.add_argument("-v", "--verbose", action="store_true", help="Print detailed commands and diagnostics.")
    return p


def main(argv: Optional[Sequence[str]] = None) -> int:
    parser = build_arg_parser()
    args = parser.parse_args(argv)

    if not args.verify and not args.all and not args.samples and not args.targets:
        parser.print_help()
        print("\nError: specify --all, --sample <name>, --target <target>, or --verify.", file=sys.stderr)
        return 2

    script_dir = Path(__file__).resolve().parent
    repo_root = (script_dir / ".." / ".." / "..").resolve()
    manifest_path = Path(args.manifest).resolve() if args.manifest else (script_dir / "shaders.json")
    try:
        manifest_rel = to_posix_rel(manifest_path, repo_root)
    except ValueError:
        manifest_rel = manifest_path.name

    try:
        _raw, groups, all_jobs, exceptions_report = load_manifest(manifest_path, repo_root)
    except GeneratorError as exc:
        print(f"ERROR (manifest): {exc}", file=sys.stderr)
        return 1

    # Validate --sample filters
    valid_samples: Set[str] = {g.sample for g in groups.values()} | set(groups.keys())
    for s in args.samples:
        if s not in valid_samples:
            print(
                f"ERROR: unknown --sample '{s}'. Available: {sorted(valid_samples)}",
                file=sys.stderr,
            )
            return 2

    selected_samples = set(args.samples)
    selected_targets = set(args.targets)

    # Select matching (output_id, target) headers cleanly so a header is always
    # rendered as a complete unit (never partially written).
    selected_groups = [
        g for g in groups.values()
        if not selected_samples or g.sample in selected_samples or g.id in selected_samples
    ]
    selected_group_ids = {g.id for g in selected_groups}

    selected_jobs = [
        j for j in all_jobs
        if j.output_id in selected_group_ids
        and (not selected_targets or j.target in selected_targets)
    ]

    if not selected_jobs:
        print("ERROR: no shader jobs matched the given filters.", file=sys.stderr)
        return 2

    try:
        scc_path = discover_scc(repo_root, args.scc)
    except GeneratorError as exc:
        print(f"ERROR: {exc}", file=sys.stderr)
        return 1

    tool_fp, scc_ver = compute_tool_fingerprint(scc_path)
    use_cache = (not args.verify) and (not args.no_cache)
    cache_dir = repo_root / "assets" / "samples" / "shaders" / "output" / ".embedder_cache"

    mode_label = "VERIFY" if args.verify else "GENERATE"
    print(f"[{mode_label}] manifest={manifest_rel} | scc={scc_path.name} ({scc_ver}) | jobs={len(selected_jobs)} | cache={'on' if use_cache else 'off'}")

    # Compile all jobs in an isolated temporary root directory
    tmp_root = Path(tempfile.mkdtemp(prefix="t3d_shader_embedder_"))
    artifacts_by_index: Dict[int, CompiledArtifact] = {}
    errors: List[str] = []

    try:
        max_workers = max(1, int(args.jobs))
        if max_workers == 1 or len(selected_jobs) == 1:
            for job in selected_jobs:
                try:
                    art = run_single_job(
                        job, scc_path, repo_root, tmp_root, cache_dir, tool_fp, use_cache, args.verbose
                    )
                    artifacts_by_index[job.index] = art
                except GeneratorError as exc:
                    errors.append(str(exc))
                    break
        else:
            with ThreadPoolExecutor(max_workers=max_workers) as pool:
                future_map = {
                    pool.submit(
                        run_single_job,
                        job,
                        scc_path,
                        repo_root,
                        tmp_root,
                        cache_dir,
                        tool_fp,
                        use_cache,
                        args.verbose,
                    ): job
                    for job in selected_jobs
                }
                for fut in as_completed(future_map):
                    try:
                        art = fut.result()
                        artifacts_by_index[art.job.index] = art
                    except GeneratorError as exc:
                        errors.append(str(exc))
    finally:
        shutil.rmtree(tmp_root, ignore_errors=True)

    if errors:
        print(f"\nERROR: {len(errors)} compilation job(s) failed; no workspace files were modified:", file=sys.stderr)
        for err in errors:
            print(f"  - {err}", file=sys.stderr)
        return 1

    # Group compiled artifacts by (output_id, target) in deterministic manifest order
    header_buckets: Dict[Tuple[str, str], List[CompiledArtifact]] = {}
    for job in selected_jobs:
        key = (job.output_id, job.target)
        header_buckets.setdefault(key, []).append(artifacts_by_index[job.index])

    rendered_headers: List[Tuple[OutputGroup, str, Path, str]] = []
    for (output_id, target), arts in header_buckets.items():
        group = groups[output_id]
        kind = arts[0].job.kind
        out_rel = group.target_paths[target]
        out_abs = repo_root / out_rel
        content = render_header(group, target, kind, arts, manifest_rel)
        rendered_headers.append((group, target, out_abs, content))

    cached_count = sum(1 for a in artifacts_by_index.values() if a.from_cache)
    compiled_count = len(artifacts_by_index) - cached_count

    if args.verify:
        verify_failed = False
        matched_headers = 0
        missing_headers = 0
        stale_headers = 0

        for group, target, out_abs, expected_content in rendered_headers:
            rel = group.target_paths[target]
            if not out_abs.is_file():
                print(f"  MISSING {rel}")
                missing_headers += 1
                verify_failed = True
                continue
            actual_bytes = out_abs.read_bytes()
            expected_bytes = expected_content.encode("utf-8")
            if actual_bytes == expected_bytes:
                print(f"  MATCH   {rel} ({len(expected_bytes)} bytes)")
                matched_headers += 1
            else:
                print(
                    f"  STALE   {rel} (workspace={len(actual_bytes)} bytes, expected={len(expected_bytes)} bytes)"
                )
                if args.verbose:
                    actual_text = actual_bytes.decode("utf-8", errors="replace")
                    diff_lines = list(
                        difflib.unified_diff(
                            actual_text.splitlines(),
                            expected_content.splitlines(),
                            fromfile=f"workspace/{rel}",
                            tofile=f"expected/{rel}",
                            n=2,
                            lineterm="",
                        )
                    )
                    for dl in diff_lines[:30]:
                        print(f"    {dl}")
                    if len(diff_lines) > 30:
                        print(f"    ... ({len(diff_lines) - 30} more diff lines)")
                stale_headers += 1
                verify_failed = True

        # Check for extra unmanaged files when verifying without --target restriction
        extra_files: List[str] = []
        legacy_notes: List[Tuple[str, str]] = []
        if not selected_targets:
            expected_by_dir: Dict[str, Set[str]] = {}
            for g in selected_groups:
                for tgt in {j.target for j in all_jobs if j.output_id == g.id}:
                    p = Path(g.target_paths[tgt])
                    expected_by_dir.setdefault(g.output_dir, set()).add(p.name)
            extra_files, legacy_notes = find_extra_files(selected_groups, expected_by_dir, repo_root)
            for ef in extra_files:
                print(f"  EXTRA   {ef} (not declared in manifest)")
                verify_failed = True

        # Print clear distinction between UNSUPPORTED and UNVERIFIED targets
        filtered_exc = [
            e for e in exceptions_report
            if (not selected_samples or e[0] in selected_samples or any(g.sample == e[0] and g.id in selected_group_ids for g in selected_groups))
            and (not selected_targets or e[2] in selected_targets)
        ]
        unsupported_exc = [e for e in filtered_exc if e[3] == "unsupported"]
        unverified_exc = [e for e in filtered_exc if e[3] == "unverified"]

        if unsupported_exc:
            print(f"\n[UNSUPPORTED] ({len(unsupported_exc)} target entries skipped by design):")
            by_reason: Dict[Tuple[str, str], List[str]] = {}
            for _sample, sid, tgt, _st, reason in unsupported_exc:
                by_reason.setdefault((tgt, reason), []).append(sid)
            for (tgt, reason), sids in sorted(by_reason.items()):
                print(f"  - target={tgt}: {len(sids)} shader(s) - {reason}")

        if unverified_exc:
            print(f"\n[UNVERIFIED] ({len(unverified_exc)} generated target entries awaiting device verification):")
            by_reason = {}
            for _sample, sid, tgt, _st, reason in unverified_exc:
                by_reason.setdefault((tgt, reason), []).append(sid)
            for (tgt, reason), sids in sorted(by_reason.items()):
                print(f"  - target={tgt}: {len(sids)} shader(s) - {reason}")

        if legacy_notes:
            print(f"\n[LEGACY-REGISTERED] ({len(legacy_notes)} file(s) retained until P6):")
            for gid, rel in legacy_notes:
                print(f"  - {rel} (group={gid})")

        print(
            f"\n[VERIFY SUMMARY] compiled={compiled_count} | matched={matched_headers} "
            f"| missing={missing_headers} | stale={stale_headers} | extra={len(extra_files)}"
        )
        return 1 if verify_failed else 0

    # Commit all generated headers atomically only after 100% of compilations succeeded
    updated_count = 0
    unchanged_count = 0
    for group, target, out_abs, content in rendered_headers:
        rel = group.target_paths[target]
        changed = write_file_atomic(out_abs, content)
        if changed:
            print(f"  UPDATED   {rel} ({len(content.encode('utf-8'))} bytes)")
            updated_count += 1
        else:
            print(f"  UNCHANGED {rel}")
            unchanged_count += 1

    print(
        f"\n[GENERATE SUMMARY] compiled={compiled_count} | cached={cached_count} "
        f"| updated={updated_count} | unchanged={unchanged_count}"
    )
    return 0


if __name__ == "__main__":
    sys.exit(main())
