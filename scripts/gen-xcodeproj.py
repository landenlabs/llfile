#!/usr/bin/env python3
# Regenerate llfile.xcodeproj (project.pbxproj + shared scheme) after adding or removing sources.
# Usage: python3 scripts/gen-xcodeproj.py [repoRoot]   (IDs are hashes of paths, so output is stable)
import glob, hashlib, os, sys

root = sys.argv[1] if len(sys.argv) > 1 else os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
os.chdir(root)

def uid(key):
    return hashlib.md5(key.encode()).hexdigest()[:24].upper()

own = [
    "llfile/dirscan.cpp", "llfile/hash.cpp", "llfile/llbase.cpp", "llfile/llcmp.cpp",
    "llfile/llcopy.cpp", "llfile/lldel.cpp", "llfile/lldir.cpp", "llfile/lldirSort.cpp",
    "llfile/llexec.cpp", "llfile/llfile.cpp", "llfile/llfind.cpp", "llfile/llinfo.cpp",
    "llfile/llmove.cpp", "llfile/llmsg.cpp", "llfile/llpath.cpp", "llfile/llprintf.cpp",
    "llfile/llreplace.cpp", "llfile/llsize.cpp", "llfile/llsupport.cpp", "llfile/llstring.cpp",
    "llfile/MemMapFile.cpp", "llfile/Security.cpp", "llfile/Compress/compress.cpp",
    "llfile/platform/llerror.cpp", "llfile/platform/lltime.cpp", "llfile/platform/llconsole.cpp",
    "llfile/platform/llprocess.cpp", "llfile/platform/lltrash.cpp", "llfile/platform/llfs.cpp",
    "llfile/platform/lldiriter.cpp", "llfile/platform/llsecurity.cpp",
]
ownHeaders = sorted(glob.glob("llfile/*.h") + glob.glob("llfile/platform/*.h"))
third = (["llfile/Compress/minilzo.c"]
         + sorted(glob.glob("ZipLib/*.cpp")) + sorted(glob.glob("ZipLib/detail/*.cpp"))
         + sorted(glob.glob("ZipLib/extlibs/zlib/*.c")) + sorted(glob.glob("ZipLib/extlibs/bzip2/*.c"))
         + sorted(glob.glob("ZipLib/extlibs/lzma/unix/*.c")))

def ftype(p):
    if p.endswith(".cpp"): return "sourcecode.cpp.cpp"
    if p.endswith(".c"):   return "sourcecode.c.c"
    return "sourcecode.c.h"

PROJ, TARGET, PRODUCT = uid("project"), uid("target"), uid("product")
MAIN, PRODUCTS = uid("group.main"), uid("group.products")
G_OWN, G_PLAT, G_THIRD = uid("group.llfile"), uid("group.platform"), uid("group.third")
SOURCES, FRAMEWORKS = uid("phase.sources"), uid("phase.frameworks")
PCL, TCL = uid("cfglist.project"), uid("cfglist.target")
P_DEBUG, P_RELEASE, T_DEBUG, T_RELEASE = uid("cfg.p.debug"), uid("cfg.p.release"), uid("cfg.t.debug"), uid("cfg.t.release")

out = []
w = out.append
w("// !$*UTF8*$!\n{\n\tarchiveVersion = 1;\n\tclasses = {\n\t};\n\tobjectVersion = 54;\n\tobjects = {\n")

w("/* Begin PBXBuildFile section */\n")
for p in own + third:
    name = os.path.basename(p)
    flags = ' settings = {COMPILER_FLAGS = "-w"; };' if p in third else ""
    w(f"\t\t{uid('build.'+p)} /* {name} in Sources */ = {{isa = PBXBuildFile; fileRef = {uid('file.'+p)} /* {name} */;{flags} }};\n")
w("/* End PBXBuildFile section */\n\n")

w("/* Begin PBXFileReference section */\n")
for p in own + ownHeaders + third:
    name = os.path.basename(p)
    w(f"\t\t{uid('file.'+p)} /* {name} */ = {{isa = PBXFileReference; fileEncoding = 4; lastKnownFileType = {ftype(p)}; name = {name}; path = {p}; sourceTree = SOURCE_ROOT; }};\n")
w(f"\t\t{PRODUCT} /* llfile */ = {{isa = PBXFileReference; explicitFileType = \"compiled.mach-o.executable\"; includeInIndex = 0; path = llfile; sourceTree = BUILT_PRODUCTS_DIR; }};\n")
w("/* End PBXFileReference section */\n\n")

w("/* Begin PBXFrameworksBuildPhase section */\n")
w(f"\t\t{FRAMEWORKS} /* Frameworks */ = {{\n\t\t\tisa = PBXFrameworksBuildPhase;\n\t\t\tbuildActionMask = 2147483647;\n\t\t\tfiles = (\n\t\t\t);\n\t\t\trunOnlyForDeploymentPostprocessing = 0;\n\t\t}};\n")
w("/* End PBXFrameworksBuildPhase section */\n\n")

def group(gid, name, children):
    w(f"\t\t{gid} /* {name} */ = {{\n\t\t\tisa = PBXGroup;\n\t\t\tchildren = (\n")
    for cid, cname in children:
        w(f"\t\t\t\t{cid} /* {cname} */,\n")
    w(f"\t\t\t);\n\t\t\tname = {name};\n\t\t\tsourceTree = \"<group>\";\n\t\t}};\n")

w("/* Begin PBXGroup section */\n")
w(f"\t\t{MAIN} = {{\n\t\t\tisa = PBXGroup;\n\t\t\tchildren = (\n\t\t\t\t{G_OWN} /* llfile */,\n\t\t\t\t{G_PLAT} /* platform */,\n\t\t\t\t{G_THIRD} /* thirdparty */,\n\t\t\t\t{PRODUCTS} /* Products */,\n\t\t\t);\n\t\t\tsourceTree = \"<group>\";\n\t\t}};\n")
mainFiles = [p for p in own + ownHeaders if "/platform/" not in p]
platFiles = [p for p in own + ownHeaders if "/platform/" in p]
group(G_OWN, "llfile", [(uid('file.'+p), os.path.basename(p)) for p in sorted(mainFiles)])
group(G_PLAT, "platform", [(uid('file.'+p), os.path.basename(p)) for p in sorted(platFiles)])
group(G_THIRD, "thirdparty", [(uid('file.'+p), os.path.basename(p)) for p in third])
group(PRODUCTS, "Products", [(PRODUCT, "llfile")])
w("/* End PBXGroup section */\n\n")

w("/* Begin PBXNativeTarget section */\n")
w(f"""\t\t{TARGET} /* llfile */ = {{
\t\t\tisa = PBXNativeTarget;
\t\t\tbuildConfigurationList = {TCL} /* Build configuration list for PBXNativeTarget "llfile" */;
\t\t\tbuildPhases = (
\t\t\t\t{SOURCES} /* Sources */,
\t\t\t\t{FRAMEWORKS} /* Frameworks */,
\t\t\t);
\t\t\tbuildRules = (
\t\t\t);
\t\t\tdependencies = (
\t\t\t);
\t\t\tname = llfile;
\t\t\tproductName = llfile;
\t\t\tproductReference = {PRODUCT} /* llfile */;
\t\t\tproductType = "com.apple.product-type.tool";
\t\t}};
""")
w("/* End PBXNativeTarget section */\n\n")

w("/* Begin PBXProject section */\n")
w(f"""\t\t{PROJ} /* Project object */ = {{
\t\t\tisa = PBXProject;
\t\t\tattributes = {{
\t\t\t\tBuildIndependentTargetsInParallel = YES;
\t\t\t\tLastUpgradeCheck = 1620;
\t\t\t\tORGANIZATIONNAME = "Dennis Lang";
\t\t\t}};
\t\t\tbuildConfigurationList = {PCL} /* Build configuration list for PBXProject "llfile" */;
\t\t\tcompatibilityVersion = "Xcode 3.2";
\t\t\tdevelopmentRegion = en;
\t\t\thasScannedForEncodings = 0;
\t\t\tknownRegions = (
\t\t\t\ten,
\t\t\t\tBase,
\t\t\t);
\t\t\tmainGroup = {MAIN};
\t\t\tproductRefGroup = {PRODUCTS} /* Products */;
\t\t\tprojectDirPath = "";
\t\t\tprojectRoot = "";
\t\t\ttargets = (
\t\t\t\t{TARGET} /* llfile */,
\t\t\t);
\t\t}};
""")
w("/* End PBXProject section */\n\n")

w("/* Begin PBXSourcesBuildPhase section */\n")
w(f"\t\t{SOURCES} /* Sources */ = {{\n\t\t\tisa = PBXSourcesBuildPhase;\n\t\t\tbuildActionMask = 2147483647;\n\t\t\tfiles = (\n")
for p in own + third:
    w(f"\t\t\t\t{uid('build.'+p)} /* {os.path.basename(p)} in Sources */,\n")
w("\t\t\t);\n\t\t\trunOnlyForDeploymentPostprocessing = 0;\n\t\t};\n")
w("/* End PBXSourcesBuildPhase section */\n\n")

common = """\t\t\t\tALWAYS_SEARCH_USER_PATHS = NO;
\t\t\t\tCLANG_CXX_LANGUAGE_STANDARD = "c++20";
\t\t\t\tCLANG_CXX_LIBRARY = "libc++";
\t\t\t\tCLANG_WARN_UNREACHABLE_CODE = YES;
\t\t\t\tCODE_SIGN_IDENTITY = "-";
\t\t\t\tDEAD_CODE_STRIPPING = YES;
\t\t\t\tENABLE_USER_SCRIPT_SANDBOXING = YES;
\t\t\t\tGCC_C_LANGUAGE_STANDARD = gnu99;
\t\t\t\tGCC_WARN_ABOUT_RETURN_TYPE = YES_ERROR;
\t\t\t\tMACOSX_DEPLOYMENT_TARGET = 15.0;
\t\t\t\tSDKROOT = macosx;
"""
def cfg(cid, name, body):
    w(f"\t\t{cid} /* {name} */ = {{\n\t\t\tisa = XCBuildConfiguration;\n\t\t\tbuildSettings = {{\n{body}\t\t\t}};\n\t\t\tname = {name};\n\t\t}};\n")

w("/* Begin XCBuildConfiguration section */\n")
cfg(P_DEBUG, "Debug", common + """\t\t\t\tCOPY_PHASE_STRIP = NO;
\t\t\t\tDEBUG_INFORMATION_FORMAT = dwarf;
\t\t\t\tENABLE_TESTABILITY = YES;
\t\t\t\tGCC_OPTIMIZATION_LEVEL = 0;
\t\t\t\tGCC_PREPROCESSOR_DEFINITIONS = (
\t\t\t\t\t"DEBUG=1",
\t\t\t\t\t"_7ZIP_ST",
\t\t\t\t\t"$(inherited)",
\t\t\t\t);
\t\t\t\tONLY_ACTIVE_ARCH = YES;
""")
cfg(P_RELEASE, "Release", common + """\t\t\t\tCOPY_PHASE_STRIP = NO;
\t\t\t\tDEBUG_INFORMATION_FORMAT = "dwarf-with-dsym";
\t\t\t\tGCC_PREPROCESSOR_DEFINITIONS = (
\t\t\t\t\t"NDEBUG=1",
\t\t\t\t\t"_7ZIP_ST",
\t\t\t\t\t"$(inherited)",
\t\t\t\t);
""")
target = """\t\t\t\tCLANG_CXX_LANGUAGE_STANDARD = "c++20";
\t\t\t\tCODE_SIGN_IDENTITY = "-";
\t\t\t\tCODE_SIGN_STYLE = Manual;
\t\t\t\tDEAD_CODE_STRIPPING = YES;
\t\t\t\tHEADER_SEARCH_PATHS = (
\t\t\t\t\t"$(SRCROOT)/llfile",
\t\t\t\t\t"$(SRCROOT)/llfile/platform",
\t\t\t\t);
\t\t\t\tMACOSX_DEPLOYMENT_TARGET = 15.0;
\t\t\t\tPRODUCT_BUNDLE_IDENTIFIER = com.landenlabs.llfile;
\t\t\t\tPRODUCT_NAME = "$(TARGET_NAME)";
\t\t\t\tPROVISIONING_PROFILE_SPECIFIER = "";
"""
cfg(T_DEBUG, "Debug", target)
cfg(T_RELEASE, "Release", target)
w("/* End XCBuildConfiguration section */\n\n")

w("/* Begin XCConfigurationList section */\n")
for lid, name, a, b in [(PCL, 'PBXProject "llfile"', P_DEBUG, P_RELEASE), (TCL, 'PBXNativeTarget "llfile"', T_DEBUG, T_RELEASE)]:
    w(f"\t\t{lid} /* Build configuration list for {name} */ = {{\n\t\t\tisa = XCConfigurationList;\n\t\t\tbuildConfigurations = (\n\t\t\t\t{a} /* Debug */,\n\t\t\t\t{b} /* Release */,\n\t\t\t);\n\t\t\tdefaultConfigurationIsVisible = 0;\n\t\t\tdefaultConfigurationName = Release;\n\t\t}};\n")
w("/* End XCConfigurationList section */\n")
w(f"\t}};\n\trootObject = {PROJ} /* Project object */;\n}}\n")

os.makedirs("llfile.xcodeproj/xcshareddata/xcschemes", exist_ok=True)
open("llfile.xcodeproj/project.pbxproj", "w").write("".join(out))

ref = f'''            <BuildableReference
               BuildableIdentifier = "primary"
               BlueprintIdentifier = "{TARGET}"
               BuildableName = "llfile"
               BlueprintName = "llfile"
               ReferencedContainer = "container:llfile.xcodeproj">
            </BuildableReference>'''
scheme = f'''<?xml version="1.0" encoding="UTF-8"?>
<Scheme
   LastUpgradeVersion = "1620"
   version = "1.3">
   <BuildAction
      parallelizeBuildables = "YES"
      buildImplicitDependencies = "YES">
      <BuildActionEntries>
         <BuildActionEntry
            buildForTesting = "YES"
            buildForRunning = "YES"
            buildForProfiling = "YES"
            buildForArchiving = "YES"
            buildForAnalyzing = "YES">
{ref}
         </BuildActionEntry>
      </BuildActionEntries>
   </BuildAction>
   <TestAction
      buildConfiguration = "Debug"
      selectedDebuggerIdentifier = "Xcode.DebuggerFoundation.Debugger.LLDB"
      selectedLauncherIdentifier = "Xcode.DebuggerFoundation.Launcher.LLDB"
      shouldUseLaunchSchemeArgsEnv = "YES">
      <Testables>
      </Testables>
   </TestAction>
   <LaunchAction
      buildConfiguration = "Debug"
      selectedDebuggerIdentifier = "Xcode.DebuggerFoundation.Debugger.LLDB"
      selectedLauncherIdentifier = "Xcode.DebuggerFoundation.Launcher.LLDB"
      launchStyle = "0"
      useCustomWorkingDirectory = "NO"
      ignoresPersistentStateOnLaunch = "NO"
      debugDocumentVersioning = "YES"
      debugServiceExtension = "internal"
      allowLocationSimulation = "YES">
      <BuildableProductRunnable
         runnableDebuggingMode = "0">
{ref.replace("            ", "         ", 1)}
      </BuildableProductRunnable>
      <CommandLineArguments>
         <CommandLineArgument
            argument = "-xd ."
            isEnabled = "YES">
         </CommandLineArgument>
      </CommandLineArguments>
   </LaunchAction>
   <ProfileAction
      buildConfiguration = "Release"
      shouldUseLaunchSchemeArgsEnv = "YES"
      savedToolIdentifier = ""
      useCustomWorkingDirectory = "NO"
      debugDocumentVersioning = "YES">
   </ProfileAction>
   <AnalyzeAction
      buildConfiguration = "Debug">
   </AnalyzeAction>
   <ArchiveAction
      buildConfiguration = "Release"
      revealArchiveInOrganizer = "YES">
   </ArchiveAction>
</Scheme>
'''
open("llfile.xcodeproj/xcshareddata/xcschemes/llfile.xcscheme", "w").write(scheme)
print("files:", len(own), "own +", len(third), "third-party,", len(ownHeaders), "headers")
