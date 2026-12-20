const std = @import("std");

pub fn build(b: *std.Build) void {
    const target = b.standardTargetOptions(.{
        .default_target = .{
            .cpu_arch = .x86_64,
            .os_tag = .windows,
            .abi = .gnu,
        },
    });
    const optimize = b.standardOptimizeOption(.{});

    const nasm_exe = b.option(
        []const u8,
        "nasm",
        "Path to nasm.exe for libjpeg-turbo SIMD assembly (auto-detected if omitted)",
    ) orelse findNasm(b);

    const is_debug = (optimize == .debug);

    const c_flags: []const []const u8 = if (is_debug) &.{
        "-DDEBUG",
        "-D_CRT_SECURE_NO_WARNINGS",
        "-DWIN32",
        "-D_WIN32",
        "-D_HAS_EXCEPTIONS=0",
        "-fno-sanitize=undefined",
        "-msse2",
        "-Wno-error",
        "-Wno-date-time",
        "-Wno-unused-command-line-argument",
    } else &.{
        "-DNDEBUG",
        "-D_CRT_SECURE_NO_WARNINGS",
        "-DWIN32",
        "-D_WIN32",
        "-D_HAS_EXCEPTIONS=0",
        "-msse2",
        "-Wno-error",
        "-Wno-date-time",
        "-Wno-unused-command-line-argument",
    };

    const cxx_flags: []const []const u8 = if (is_debug) &.{
        "-std=c++17",
        "-DDEBUG",
        "-D_CRT_SECURE_NO_WARNINGS",
        "-DWIN32",
        "-D_WIN32",
        "-D_HAS_EXCEPTIONS=0",
        "-fno-rtti",
        "-fno-exceptions",
        "-fms-extensions",
        "-fno-sanitize=undefined",
        "-msse2",
        "-Wno-error",
        "-Wno-date-time",
        "-Wno-unused-command-line-argument",
        "-Wno-writable-strings",
        "-Wno-unused-parameter",
        "-Wno-reserved-user-defined-literal",
        "-Wno-c++11-narrowing",
        "-Wno-microsoft-cast",
        "-Wno-switch",
        "-Wno-tautological-undefined-compare",
        "-Wno-format-security",
        "-Wno-parentheses-equality",
    } else &.{
        "-std=c++17",
        "-DNDEBUG",
        "-D_CRT_SECURE_NO_WARNINGS",
        "-DWIN32",
        "-D_WIN32",
        "-D_HAS_EXCEPTIONS=0",
        "-fno-rtti",
        "-fno-exceptions",
        "-fms-extensions",
        "-msse2",
        "-Wno-error",
        "-Wno-date-time",
        "-Wno-unused-command-line-argument",
        "-Wno-writable-strings",
        "-Wno-unused-parameter",
        "-Wno-reserved-user-defined-literal",
        "-Wno-c++11-narrowing",
        "-Wno-microsoft-cast",
        "-Wno-switch",
        "-Wno-tautological-undefined-compare",
        "-Wno-format-security",
        "-Wno-parentheses-equality",
    };

    // -------------------------------------------------------------------------
    // 1. botlib (static library)
    // -------------------------------------------------------------------------
    const botlib_mod = b.createModule(.{
        .target = target,
        .optimize = optimize,
        .link_libc = true,
        .link_libcpp = (target.result.abi != .msvc),
    });
    botlib_mod.addCMacro("BOTLIB", "1");
    botlib_mod.addCSourceFiles(.{
        .files = &.{
            "code/botlib/be_aas_bspq3.cpp",
            "code/botlib/be_aas_cluster.cpp",
            "code/botlib/be_aas_debug.cpp",
            "code/botlib/be_aas_entity.cpp",
            "code/botlib/be_aas_file.cpp",
            "code/botlib/be_aas_main.cpp",
            "code/botlib/be_aas_move.cpp",
            "code/botlib/be_aas_optimize.cpp",
            "code/botlib/be_aas_reach.cpp",
            "code/botlib/be_aas_route.cpp",
            "code/botlib/be_aas_routealt.cpp",
            "code/botlib/be_aas_sample.cpp",
            "code/botlib/be_ai_char.cpp",
            "code/botlib/be_ai_chat.cpp",
            "code/botlib/be_ai_gen.cpp",
            "code/botlib/be_ai_goal.cpp",
            "code/botlib/be_ai_move.cpp",
            "code/botlib/be_ai_weap.cpp",
            "code/botlib/be_ai_weight.cpp",
            "code/botlib/be_ea.cpp",
            "code/botlib/be_interface.cpp",
            "code/botlib/l_crc.cpp",
            "code/botlib/l_libvar.cpp",
            "code/botlib/l_log.cpp",
            "code/botlib/l_memory.cpp",
            "code/botlib/l_precomp.cpp",
            "code/botlib/l_script.cpp",
            "code/botlib/l_struct.cpp",
        },
        .flags = cxx_flags,
    });
    const botlib_lib = b.addLibrary(.{
        .linkage = .static,
        .name = "botlib",
        .root_module = botlib_mod,
    });

    // -------------------------------------------------------------------------
    // 2. libjpeg-turbo (static library + NASM x64 SIMD)
    // -------------------------------------------------------------------------
    const jpeg_mod = b.createModule(.{
        .target = target,
        .optimize = optimize,
        .link_libc = true,
    });
    jpeg_mod.addCMacro("WITH_SIMD", "1");
    jpeg_mod.addCMacro("SIZEOF_SIZE_T", "8");
    jpeg_mod.addIncludePath(b.path("code/libjpeg-turbo"));
    jpeg_mod.addIncludePath(b.path("code/libjpeg-turbo/simd"));
    jpeg_mod.addCSourceFiles(.{
        .files = &.{
            "code/libjpeg-turbo/jcapimin.c",
            "code/libjpeg-turbo/jcapistd.c",
            "code/libjpeg-turbo/jccoefct.c",
            "code/libjpeg-turbo/jccolor.c",
            "code/libjpeg-turbo/jcdctmgr.c",
            "code/libjpeg-turbo/jchuff.c",
            "code/libjpeg-turbo/jcinit.c",
            "code/libjpeg-turbo/jcmainct.c",
            "code/libjpeg-turbo/jcmarker.c",
            "code/libjpeg-turbo/jcmaster.c",
            "code/libjpeg-turbo/jcomapi.c",
            "code/libjpeg-turbo/jcparam.c",
            "code/libjpeg-turbo/jcphuff.c",
            "code/libjpeg-turbo/jcprepct.c",
            "code/libjpeg-turbo/jcsample.c",
            "code/libjpeg-turbo/jctrans.c",
            "code/libjpeg-turbo/jdapimin.c",
            "code/libjpeg-turbo/jdapistd.c",
            "code/libjpeg-turbo/jdatadst.c",
            "code/libjpeg-turbo/jdatasrc.c",
            "code/libjpeg-turbo/jdcoefct.c",
            "code/libjpeg-turbo/jdcolor.c",
            "code/libjpeg-turbo/jddctmgr.c",
            "code/libjpeg-turbo/jdhuff.c",
            "code/libjpeg-turbo/jdinput.c",
            "code/libjpeg-turbo/jdmainct.c",
            "code/libjpeg-turbo/jdmarker.c",
            "code/libjpeg-turbo/jdmaster.c",
            "code/libjpeg-turbo/jdmerge.c",
            "code/libjpeg-turbo/jdphuff.c",
            "code/libjpeg-turbo/jdpostct.c",
            "code/libjpeg-turbo/jdsample.c",
            "code/libjpeg-turbo/jdtrans.c",
            "code/libjpeg-turbo/jerror.c",
            "code/libjpeg-turbo/jfdctflt.c",
            "code/libjpeg-turbo/jfdctfst.c",
            "code/libjpeg-turbo/jfdctint.c",
            "code/libjpeg-turbo/jidctflt.c",
            "code/libjpeg-turbo/jidctfst.c",
            "code/libjpeg-turbo/jidctint.c",
            "code/libjpeg-turbo/jidctred.c",
            "code/libjpeg-turbo/jmemmgr.c",
            "code/libjpeg-turbo/jquant1.c",
            "code/libjpeg-turbo/jquant2.c",
            "code/libjpeg-turbo/jutils.c",
            "code/libjpeg-turbo/simd/jsimd_x86_64.c",
        },
        .flags = c_flags,
    });

    const nasm_sources = [_][]const u8{
        "jccolor-sse2-64",
        "jcgray-sse2-64",
        "jchuff-sse2-64",
        "jcsample-sse2-64",
        "jdcolor-sse2-64",
        "jdmerge-sse2-64",
        "jdsample-sse2-64",
        "jfdctflt-sse-64",
        "jfdctfst-sse2-64",
        "jfdctint-sse2-64",
        "jidctflt-sse2-64",
        "jidctfst-sse2-64",
        "jidctint-sse2-64",
        "jidctred-sse2-64",
        "jquantf-sse2-64",
        "jquanti-sse2-64",
    };

    for (nasm_sources) |asm_name| {
        const nasm_run = b.addSystemCommand(&.{nasm_exe});
        const out_obj = nasm_run.addOutputFileArg2(b.fmt("{s}.obj", .{asm_name}), .{ .prefix = "-o" });
        nasm_run.addArgs(&.{
            "-fwin64",
            "-DWIN64",
            "-D__x86_64__",
            "-Icode/libjpeg-turbo/",
            "-Icode/libjpeg-turbo/win/",
            "-Icode/libjpeg-turbo/simd/",
        });
        nasm_run.addFileArg(b.path(b.fmt("code/libjpeg-turbo/simd/{s}.asm", .{asm_name})));
        jpeg_mod.addObjectFile(out_obj);
    }

    const jpeg_lib = b.addLibrary(.{
        .linkage = .static,
        .name = "libjpeg-turbo",
        .root_module = jpeg_mod,
    });

    // -------------------------------------------------------------------------
    // 3. renderer (D3D12 static library)
    // -------------------------------------------------------------------------
    const renderer_mod = b.createModule(.{
        .target = target,
        .optimize = optimize,
        .link_libc = true,
        .link_libcpp = (target.result.abi != .msvc),
    });
    if (target.result.abi == .gnu) {
        renderer_mod.addCMacro("WIDL_EXPLICIT_AGGREGATE_RETURNS", "1");
    }
    renderer_mod.addIncludePath(b.path("code"));
    renderer_mod.addIncludePath(b.path("code/imgui"));
    renderer_mod.addCSourceFiles(.{
        .files = &.{
            "code/renderer/D3D12MemAlloc.cpp",
            "code/renderer/crp_dof_accum.cpp",
            "code/renderer/crp_dof_gather.cpp",
            "code/renderer/crp_dynamic_lights.cpp",
            "code/renderer/crp_gbuffer_viz.cpp",
            "code/renderer/crp_geometry.cpp",
            "code/renderer/crp_magnifier.cpp",
            "code/renderer/crp_main.cpp",
            "code/renderer/crp_motion_blur.cpp",
            "code/renderer/crp_nano_vdb.cpp",
            "code/renderer/crp_opaque.cpp",
            "code/renderer/crp_particles.cpp",
            "code/renderer/crp_prepass.cpp",
            "code/renderer/crp_raytracing.cpp",
            "code/renderer/crp_sun_editor.cpp",
            "code/renderer/crp_sunlight.cpp",
            "code/renderer/crp_tone_map.cpp",
            "code/renderer/crp_transp_draw.cpp",
            "code/renderer/crp_transp_resolve.cpp",
            "code/renderer/crp_volumetric_light.cpp",
            "code/renderer/grp_blit.cpp",
            "code/renderer/grp_geometry.cpp",
            "code/renderer/grp_main.cpp",
            "code/renderer/grp_post.cpp",
            "code/renderer/grp_smaa.cpp",
            "code/renderer/grp_world.cpp",
            "code/renderer/rhi_d3d12.cpp",
            "code/renderer/srp_im3d.cpp",
            "code/renderer/srp_imgui.cpp",
            "code/renderer/srp_main.cpp",
            "code/renderer/srp_mip_gen.cpp",
            "code/renderer/srp_nuklear.cpp",
            "code/renderer/srp_ui.cpp",
            "code/renderer/stb_image.cpp",
            "code/renderer/tr_backend.cpp",
            "code/renderer/tr_bsp.cpp",
            "code/renderer/tr_cmds.cpp",
            "code/renderer/tr_curve.cpp",
            "code/renderer/tr_gui.cpp",
            "code/renderer/tr_image.cpp",
            "code/renderer/tr_image_scale.cpp",
            "code/renderer/tr_init.cpp",
            "code/renderer/tr_light.cpp",
            "code/renderer/tr_main.cpp",
            "code/renderer/tr_marks.cpp",
            "code/renderer/tr_mesh.cpp",
            "code/renderer/tr_model.cpp",
            "code/renderer/tr_noise.cpp",
            "code/renderer/tr_nuklear.cpp",
            "code/renderer/tr_renderdoc.cpp",
            "code/renderer/tr_scene.cpp",
            "code/renderer/tr_shade_calc.cpp",
            "code/renderer/tr_shader.cpp",
            "code/renderer/tr_sky.cpp",
            "code/renderer/tr_surface.cpp",
            "code/renderer/tr_world.cpp",
        },
        .flags = cxx_flags,
    });
    const renderer_lib = b.addLibrary(.{
        .linkage = .static,
        .name = "renderer",
        .root_module = renderer_mod,
    });

    // -------------------------------------------------------------------------
    // Shared engine / server / Win32 source lists
    // -------------------------------------------------------------------------
    const common_cpp_files: []const []const u8 = &.{
        "code/qcommon/cm_load.cpp",
        "code/qcommon/cm_patch.cpp",
        "code/qcommon/cm_polylib.cpp",
        "code/qcommon/cm_test.cpp",
        "code/qcommon/cm_trace.cpp",
        "code/qcommon/cmd.cpp",
        "code/qcommon/common.cpp",
        "code/qcommon/crash.cpp",
        "code/qcommon/cvar.cpp",
        "code/qcommon/files.cpp",
        "code/qcommon/huffman.cpp",
        "code/qcommon/huffman_static.cpp",
        "code/qcommon/json.cpp",
        "code/qcommon/md4.cpp",
        "code/qcommon/md5.cpp",
        "code/qcommon/msg.cpp",
        "code/qcommon/net_chan.cpp",
        "code/qcommon/net_ip.cpp",
        "code/qcommon/unzip.cpp",
        "code/qcommon/vm.cpp",
        "code/qcommon/vm_interpreted.cpp",
        "code/qcommon/vm_x86.cpp",
        "code/server/sv_bot.cpp",
        "code/server/sv_ccmds.cpp",
        "code/server/sv_client.cpp",
        "code/server/sv_game.cpp",
        "code/server/sv_init.cpp",
        "code/server/sv_main.cpp",
        "code/server/sv_net_chan.cpp",
        "code/server/sv_snapshot.cpp",
        "code/server/sv_world.cpp",
        "code/win32/win_exception.cpp",
        "code/win32/win_main.cpp",
        "code/win32/win_shared.cpp",
        "code/win32/win_syscon.cpp",
    };

    const common_c_files: []const []const u8 = &.{
        "code/qcommon/q_math.c",
        "code/qcommon/q_shared.c",
    };

    const common_win_libs: []const []const u8 = &.{
        "Winmm",
        "ws2_32",
        "Version",
        "Shlwapi",
        "User32",
        "Gdi32",
        "Shell32",
        "Ole32",
        "Advapi32",
    };

    // -------------------------------------------------------------------------
    // 4. cnq3 client executable
    // -------------------------------------------------------------------------
    const cnq3_mod = b.createModule(.{
        .target = target,
        .optimize = optimize,
        .link_libc = true,
        .link_libcpp = (target.result.abi != .msvc),
    });
    cnq3_mod.addIncludePath(b.path("code/imgui"));
    cnq3_mod.addCSourceFiles(.{
        .files = &.{
            "code/client/cl_avi.cpp",
            "code/client/cl_browser.cpp",
            "code/client/cl_cgame.cpp",
            "code/client/cl_cin.cpp",
            "code/client/cl_console.cpp",
            "code/client/cl_demo.cpp",
            "code/client/cl_download.cpp",
            "code/client/cl_imgui.cpp",
            "code/client/cl_input.cpp",
            "code/client/cl_keys.cpp",
            "code/client/cl_main.cpp",
            "code/client/cl_net_chan.cpp",
            "code/client/cl_parse.cpp",
            "code/client/cl_profiler.cpp",
            "code/client/cl_scrn.cpp",
            "code/client/cl_ui.cpp",
            "code/client/snd_codec.cpp",
            "code/client/snd_codec_wav.cpp",
            "code/client/snd_dma.cpp",
            "code/client/snd_main.cpp",
            "code/client/snd_mem.cpp",
            "code/client/snd_mix.cpp",
            "code/im3d/im3d.cpp",
            "code/imgui/imgui.cpp",
            "code/imgui/imgui_demo.cpp",
            "code/imgui/imgui_draw.cpp",
            "code/imgui/imgui_tables.cpp",
            "code/imgui/imgui_widgets.cpp",
            "code/implot/implot.cpp",
            "code/implot/implot_demo.cpp",
            "code/implot/implot_items.cpp",
            "code/win32/win_gui.cpp",
            "code/win32/win_hotkey.cpp",
            "code/win32/win_input.cpp",
            "code/win32/win_rawinput.cpp",
            "code/win32/win_snd.cpp",
            "code/win32/win_video.cpp",
            "code/win32/win_wndproc.cpp",
        },
        .flags = cxx_flags,
    });
    cnq3_mod.addCSourceFiles(.{
        .files = common_cpp_files,
        .flags = cxx_flags,
    });
    cnq3_mod.addCSourceFiles(.{
        .files = common_c_files,
        .flags = c_flags,
    });

    cnq3_mod.linkLibrary(botlib_lib);
    cnq3_mod.linkLibrary(renderer_lib);
    cnq3_mod.linkLibrary(jpeg_lib);
    if (target.result.abi == .msvc) {
        cnq3_mod.addObjectFile(b.path("code/nvapi/nvapi64.lib"));
    } else {
        cnq3_mod.addCSourceFile(.{
            .file = b.path("code/nvapi/nvapi_gnu.cpp"),
            .flags = cxx_flags,
        });
    }

    for (common_win_libs) |lib_name| {
        cnq3_mod.linkSystemLibrary(lib_name, .{});
    }
    cnq3_mod.linkSystemLibrary("D3D12", .{});
    cnq3_mod.linkSystemLibrary("DXGI", .{});
    cnq3_mod.linkSystemLibrary("Dwmapi", .{});

    cnq3_mod.addWin32ResourceFile(.{ .file = b.path("code/win32/winquake.rc") });

    const exe = b.addExecutable(.{
        .name = "cnq3",
        .root_module = cnq3_mod,
        .win32_manifest = b.path("code/win32/client.manifest"),
    });
    exe.rc_includes = if (target.result.abi == .msvc) .msvc else .gnu;
    exe.subsystem = .windows;
    exe.stack_size = 8388608;
    if (target.result.abi == .msvc) {
        exe.entry = .{ .symbol_name = "WinMainCRTStartup" };
    }
    const install_client = b.addInstallArtifact(exe, .{});
    b.getInstallStep().dependOn(&install_client.step);

    const client_step = b.step("client", "Build cnq3 client executable");
    client_step.dependOn(&install_client.step);

    // -------------------------------------------------------------------------
    // 5. cnq3-server dedicated server executable
    // -------------------------------------------------------------------------
    const server_mod = b.createModule(.{
        .target = target,
        .optimize = optimize,
        .link_libc = true,
        .link_libcpp = (target.result.abi != .msvc),
    });
    server_mod.addCMacro("DEDICATED", "1");
    server_mod.addCSourceFiles(.{
        .files = common_cpp_files,
        .flags = cxx_flags,
    });
    server_mod.addCSourceFiles(.{
        .files = common_c_files,
        .flags = c_flags,
    });
    server_mod.linkLibrary(botlib_lib);
    for (common_win_libs) |lib_name| {
        server_mod.linkSystemLibrary(lib_name, .{});
    }
    server_mod.addWin32ResourceFile(.{ .file = b.path("code/win32/winquake.rc") });

    const server_exe = b.addExecutable(.{
        .name = "cnq3-server",
        .root_module = server_mod,
    });
    server_exe.rc_includes = if (target.result.abi == .msvc) .msvc else .gnu;
    server_exe.subsystem = .windows;
    server_exe.stack_size = 8388608;
    if (target.result.abi == .msvc) {
        server_exe.entry = .{ .symbol_name = "WinMainCRTStartup" };
    }
    const install_server = b.addInstallArtifact(server_exe, .{});
    b.getInstallStep().dependOn(&install_server.step);

    const server_step = b.step("server", "Build cnq3-server executable");
    server_step.dependOn(&install_server.step);

    // -------------------------------------------------------------------------
    // 6. shadercomp shader compiler tool executable
    // -------------------------------------------------------------------------
    const shadercomp_mod = b.createModule(.{
        .target = target,
        .optimize = optimize,
        .link_libc = true,
        .link_libcpp = (target.result.abi != .msvc),
    });
    shadercomp_mod.addCSourceFile(.{
        .file = b.path("code/shadercomp/shadercomp.cpp"),
        .flags = cxx_flags,
    });
    shadercomp_mod.linkSystemLibrary("Shlwapi", .{});
    shadercomp_mod.linkSystemLibrary("Winmm", .{});

    const shadercomp_exe = b.addExecutable(.{
        .name = "shadercomp",
        .root_module = shadercomp_mod,
    });
    shadercomp_exe.subsystem = .console;
    const install_shadercomp = b.addInstallArtifact(shadercomp_exe, .{});
    b.getInstallStep().dependOn(&install_shadercomp.step);

    const shadercomp_step = b.step("shadercomp", "Build shadercomp executable");
    shadercomp_step.dependOn(&install_shadercomp.step);
}

fn findNasm(b: *std.Build) []const u8 {
    if (b.findProgram(.{ .names = &.{"nasm"} })) |found| {
        return found;
    }

    var candidates: [3][]const u8 = undefined;
    var count: usize = 0;

    if (b.graph.environ_map.get("LOCALAPPDATA")) |local_app_data| {
        candidates[count] = b.pathJoin(&.{ local_app_data, "bin", "NASM", "nasm.exe" });
        count += 1;
    }
    if (b.graph.environ_map.get("ProgramFiles")) |prog_files| {
        candidates[count] = b.pathJoin(&.{ prog_files, "NASM", "nasm.exe" });
        count += 1;
    }
    if (b.graph.environ_map.get("ProgramFiles(x86)")) |prog_files_x86| {
        candidates[count] = b.pathJoin(&.{ prog_files_x86, "NASM", "nasm.exe" });
        count += 1;
    }

    if (count > 0) {
        if (b.findProgram(.{ .names = candidates[0..count] })) |found| {
            return found;
        }
    }

    return "nasm";
}
