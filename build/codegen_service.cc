#include <clang/Frontend/FrontendActions.h>
#include <clang/Tooling/CommonOptionsParser.h>
#include <clang/Tooling/Tooling.h>
#include <clang/AST/AST.h>
#include <clang/AST/RecursiveASTVisitor.h>
#include <fstream>
#include <iostream>
#include <ostream>
#include <filesystem>
#include <string>
#include <vector>
#include "../util/file.hh"


using namespace clang;


using any_variant = std::variant<
    int,
    std::string,
    bool,
    std::unordered_map<std::string,std::string>
>;

using CodeGenContext = std::unordered_map<std::string,std::vector<std::vector<any_variant>>>;

std::string p_str(std::string func,std::string attr) {
    std::cout<<"当前函数是："<<func<<",其属性是："<<attr;
    return "当前函数是："+ func+",其属性是："+attr;
}

/*
 * 1 不允许多个AtomBase
 * 2 不允许循环继承
 */
class ServiceVisitor : public RecursiveASTVisitor<ServiceVisitor> {

public:
    CodeGenContext& routes;
    ASTContext& ctx;
    ServiceVisitor(CodeGenContext& context,ASTContext& ctx) : routes(context), ctx(ctx) {
    }

    std::string getBaseName(const clang::CXXBaseSpecifier &base) {
        const clang::Type* t = base.getType().getCanonicalType().getTypePtr();

        if (const auto* spec = llvm::dyn_cast<const clang::TemplateSpecializationType>(t)) {
            if (auto* tmpl = spec->getTemplateName().getAsTemplateDecl()) {
                return tmpl->getNameAsString();
            }
        } else if (const auto* record = t->getAs<clang::RecordType>()) {
            if (auto* decl = llvm::dyn_cast<clang::CXXRecordDecl>(record->getDecl())) {
                return decl->getNameAsString();
            }
        }
        return "";
    }

    bool isDerivedFromAtomBase(const CXXRecordDecl* decl) {
        if (!decl || !decl->hasDefinition() || !decl->isCompleteDefinition()) return false;

        for (auto &base : decl->bases()) {
            if (getBaseName(base)=="AtomBase")return true;

            QualType baseType = base.getType();
            if (baseType.isNull()) continue;
            const Type* unwrappedType = baseType.getCanonicalType().getTypePtr();
            if (!unwrappedType)continue;
            // 递归检查基类
            // if (const auto* baseRecord = dyn_cast<CXXRecordDecl>(unwrappedType->getAsCXXRecordDecl())) {
            if (const CXXRecordDecl* baseRecord = unwrappedType->getAsCXXRecordDecl()) {
                if (isDerivedFromAtomBase(baseRecord)) {
                    return true;
                }
            }
        }

        return false;
    }


    bool VisitCXXRecordDecl(CXXRecordDecl* cls) {
    // --- [Log 0] 入口检查 ---
    llvm::errs()<<"开始visit\n";

    if (!cls) {
        llvm::errs() << "[DEBUG] VisitCXXRecordDecl: Received NULL class pointer!\n";
        return true;
    }



    if (!cls->hasDefinition()) {
        // 只有声明没有定义的类（通常是前向声明），跳过
        // llvm::errs() << "[DEBUG] Skip forward declaration: " << cls->getNameAsString() << "\n";
        return true;
    }

    SourceManager &sm = ctx.getSourceManager();



    std::string className = cls->getNameAsString();
    llvm::errs() << "\n[DEBUG] ==========================================\n";
    llvm::errs() << "[DEBUG] Processing Class: " << className << "\n";
    llvm::errs() << "[DEBUG] IsCompleteDefinition: " << (cls->isCompleteDefinition() ? "Yes" : "No") << "\n";

    // -------------------------
    // 1. 判断继承 AtomBase
    // -------------------------
    bool is_atom = false;
    llvm::errs() << "[DEBUG] Checking bases for '" << className << "' (Count: " << cls->getNumBases() << ")...\n";

    // for (const auto &baseSpecifier : cls->bases()) {
    //     QualType baseQualType = baseSpecifier.getType();
    //
    //     // [Log 1.1] 检查 QualType 是否为空
    //     if (baseQualType.isNull()) {
    //         llvm::errs() << "  -> [WARN] Base type is NULL (Dependency unresolved?). Skipping.\n";
    //         continue;
    //     }
    //
    //     const Type* baseTypePtr = baseQualType.getTypePtr();
    //     // [Log 1.2] 检查 Type 指针是否为空 (这是之前崩溃的高发区)
    //     if (!baseTypePtr) {
    //         llvm::errs() << "  -> [WARN] Base TypePtr is NULL (DependentType?). Skipping.\n";
    //         continue;
    //     }
    //
    //     // 获取未限定的类型字符串
    //     QualType unqualifiedType = baseQualType.getUnqualifiedType();
    //     std::string base_name = unqualifiedType.getAsString();
    //
    //     llvm::errs() << "  -> [INFO] Found Base: '" << base_name << "'\n";
    //
    //     if (base_name.find("AtomBase") != std::string::npos) {
    //         llvm::errs() << "  -> [MATCH] Found AtomBase inheritance!\n";
    //         is_atom = true;
    //         break;
    //     }
    // }
    is_atom = isDerivedFromAtomBase(cls);
        // cls->dumpColor();
        // std::cout<< "++++++++++++++++++++++++" <<std::endl;
    if (!is_atom) {
        llvm::errs() << "[DEBUG] Class '" << className << "' does NOT inherit from AtomBase. Skipping.\n";
        return true;
    }
    llvm::errs() << "[DEBUG] Class '" << className << "' IS an AtomBase subclass.\n";

    // -------------------------
    // 2. 获取 __prefix
    // -------------------------
    std::string prefix;
    llvm::errs() << "[DEBUG] Scanning fields for '__prefix'...\n";

    // 注意：fields() 返回的是 FieldDecl* 迭代器范围
    for (auto field : cls->fields()) {
        if (!field) continue;
        std::string fieldName = field->getNameAsString();

        if (fieldName != "__prefix") {
            // llvm::errs() << "  -> Skip field: " << fieldName << "\n";
            continue;
        }

        llvm::errs() << "  -> [FOUND] Field '__prefix' found.\n";

        auto init = field->getInClassInitializer();
        if (!init) {
            llvm::errs() << "  -> [WARN] Field '__prefix' has no in-class initializer.\n";
            continue;
        }

        // 忽略隐式转换节点，直达核心表达式
        Expr* cleanInit = init->IgnoreImplicit();
        llvm::errs() << "  -> [INFO] Initializer Type: " << cleanInit->getStmtClassName() << "\n";

        // 情况 A: 直接字符串字面量 "abc"
        if (auto str = llvm::dyn_cast<StringLiteral>(cleanInit)) {
            prefix = str->getString().str();
            llvm::errs() << "  -> [SUCCESS] Extracted prefix (StringLiteral): '" << prefix << "'\n";
        }
        // 情况 B: 构造函数调用 std::string("abc")
        else if (auto construct = llvm::dyn_cast<CXXConstructExpr>(cleanInit)) {
            llvm::errs() << "  -> [INFO] Found CXXConstructExpr, checking args (Count: " << construct->getNumArgs() << ")...\n";
            for (const auto* arg : construct->arguments()) {
                if (!arg) continue;
                const Expr* cleanArg = arg->IgnoreImplicit();

                if (auto str = llvm::dyn_cast<StringLiteral>(cleanArg)) {
                    prefix = str->getString().str();
                    llvm::errs() << "  -> [SUCCESS] Extracted prefix (from CXXConstructExpr arg): '" << prefix << "'\n";
                    break;
                } else {
                    llvm::errs() << "     -> Arg Type: " << cleanArg->getStmtClassName() << " (Not StringLiteral)\n";
                }
            }
        } else {
            llvm::errs() << "  -> [WARN] Unknown initializer type for __prefix: " << cleanInit->getStmtClassName() << "\n";
        }
    }

    if (prefix.empty()) {
        llvm::errs() << "[DEBUG] Class '" << className << "' has empty prefix. Skipping.\n";
        return true;
    }
    llvm::errs() << "[DEBUG] Final Prefix for '" << className << "': '" << prefix << "'\n";

    // -------------------------
    // 3. 遍历类方法
    // -------------------------
    llvm::errs() << "[DEBUG] Scanning methods for '" << className << "'...\n";

    for (auto method : cls->methods()) {
        if (!method) continue;
        // 只处理当前 .cc 文件里的代码
        if (!sm.isInMainFile(method->getLocation()))
            continue;
        std::string methodName = method->getNameAsString();
        bool isImplicit = method->isImplicit();
        bool hasBody = method->hasBody();
        bool isPureVirtual = method->isPureVirtual();
        bool isUserProvided = method->isUserProvided();

        // [Log 3.1] 方法基本信息
        llvm::errs() << "  -> [METHOD] " << methodName
                     << " (Implicit:" << (isImplicit ? "Y" : "N")
                     << ", HasBody:" << (hasBody ? "Y" : "N")
                     << ", PureVirtual:" << (isPureVirtual ? "Y" : "N")
                     << ", UserProvided:" << (isUserProvided ? "Y" : "N")
                     << ")\n";

        // 过滤策略：
        // 1. 如果是隐式的（编译器生成的默认构造/析构等），通常不需要处理，除非你有特殊需求
        if (isImplicit) {
            llvm::errs() << "     -> [SKIP] Ignoring implicit method.\n";
            continue;
        }

        // 2. 如果没有函数体且不是纯虚函数，说明只是声明，无法获取详细逻辑（视需求而定，这里选择跳过）
        if (!isUserProvided && !isPureVirtual) { //  !hasBody &&
            llvm::errs() << "     -> [SKIP] No body and not pure virtual.\n";
            continue;
        }

        // 3. 查找 REG 注解
        std::string route;
        bool hasAnnotate = false;

        for (auto attr : method->attrs()) {
            if (!attr) continue;
            if (auto ann = llvm::dyn_cast<AnnotateAttr>(attr)) {
                route = ann->getAnnotation().str();
                hasAnnotate = true;
                llvm::errs() << "     -> [ANNOTATION] Found: '" << route << "'\n";
            } else {
                // llvm::errs() << "     -> Attr Type: " << attr->getAttrName() << "\n";
            }
        }

        if (!hasAnnotate || route.empty()) {
            llvm::errs() << "     -> [SKIP] No valid REG annotation found.\n";
            continue;
        }

        SourceLocation loc = method->getParent()->getLocation();

        std::string file =
            sm.getFilename(sm.getSpellingLoc(loc)).str();

        // 4. 收集成功信息
        llvm::errs() << "     -> [MATCH] >>> " << className << "::" << methodName
                     << " | prefix=" << prefix << " route=" << route << "\n";

            // 调用你的原始输出函数
            if (!routes.contains(prefix)) {
                routes[prefix] = {};
            }
            auto& value_arr = routes[prefix];
            value_arr.push_back({
                file,className,methodName,route
            });

        }

        llvm::errs() << "[DEBUG] Finished processing Class: " << className << "\n";
        return true;
    }

};





bool isHeaderFile(const ASTContext& Context) {
    const auto& sm = Context.getSourceManager();
    const auto& mainFileId = sm.getMainFileID();

    SourceLocation loc = sm.getLocForStartOfFile(mainFileId);
    std::string filename = sm.getFilename(loc).str();

    return filename.find(".h") != std::string::npos ||
           filename.find(".hpp") != std::string::npos;
}
class ServiceConsumer:public ASTConsumer {
public:
    CodeGenContext& routes;
    ServiceConsumer(CodeGenContext& content):routes(content){}

    void HandleTranslationUnit(ASTContext &Ctx) override {

        // 只处理头文件
        // if (!isHeaderFile(Ctx))return;


        ServiceVisitor visitor{routes,Ctx};
        visitor.TraverseDecl(Ctx.getTranslationUnitDecl());
    };

};

class ServiceAction:public ASTFrontendAction {
public:
    CodeGenContext& routes;




    std::unique_ptr<ASTConsumer>
    CreateASTConsumer(CompilerInstance&,StringRef)override {
        return std::make_unique<ServiceConsumer>(routes);
    }

    ServiceAction(CodeGenContext &context):routes(context) {

    }

    void EndSourceFileAction() override {
        // 每个文件结束时打印
        llvm::errs() << "Parsed file: "
                     << getCurrentFile().str()
                     << "\n";
    }

};



class ServiceActionFactory : public tooling::FrontendActionFactory {
public:
    ServiceActionFactory(CodeGenContext& context)
        : context(context) {}

    std::unique_ptr<FrontendAction> create() override {

        return std::make_unique<ServiceAction>(context);
    }

private:
    CodeGenContext& context;
};

template<typename ... Ts>
struct overload:Ts...{
    using Ts::operator() ...;
};

const auto visitor = overload{
    [](int x){return std::to_string(x);},
    [](std::string x){return x;},
    [](bool x){return x?std::string("1"):std::string("0");},
    [](std::unordered_map<std::string, std::string> x){assert("没实现");return std::string("{}");}
};

std::string p_str(std::vector<any_variant> v) {
    std::string result;

    for (size_t i = 0; i < v.size(); ++i) {
        result += "[" + std::to_string(i) + "]: ";
        result += std::visit(visitor, v[i]);
    }

    std::cout << result;
    return result;
}


// void code_gen(CodeGenContext Ctx){
//
//
//
//     for (auto &r : Ctx) {
//         std::ofstream out(r.first + "_routes.cpp");
//         out<< "当前的前缀是：" << r.first<<":\n";
//         for (auto v:r.second) {
//             out<< "\t" << p_str(v) <<"\n";
//         }
//         out.close();
//     }
//
// }


// void code_gen(CodeGenContext Ctx){
//
//     llvm::errs() << "[CODE_GEN] Starting code generation, context size: " << Ctx.size() << "\n";
//
//     for (auto &r : Ctx) {
//         std::string filename = r.first + "_routes.cpp";
//         llvm::errs() << "[CODE_GEN] Creating file: " << filename << ", prefix: " << r.first << "\n";
//
//         std::ofstream out(filename);
//         if (!out.is_open()) {
//             llvm::errs() << "[ERROR] Failed to open file: " << filename << "\n";
//             continue;
//         }
//
//         out << "当前的前缀是：" << r.first << ":\n";
//         llvm::errs() << "[CODE_GEN] Writing methods count: " << r.second.size() << "\n";
//
//         for (auto v : r.second) {// ... existing code ...
//
//
//             std::string content = p_str(v);
//             out << "\t" << content << "\n";
//             llvm::errs() << "[CODE_GEN] Wrote: " << content << "\n";
//         }
//
//         out.close();
//         llvm::errs() << "[CODE_GEN] File closed: " << filename << "\n";
//     }
//
// }
/// \param Ctx      parsed code-gen context
/// \param out_dir  destination directory for generated files (empty = cwd)
/// \param project  project name prefix prepended to output filenames (empty = no prefix)
void code_gen(CodeGenContext Ctx,
              const std::string& out_dir  = "",
              const std::string& project  = "") {


    std::vector<std::string> generated_files;
    llvm::errs() << "[CODE_GEN] Starting code generation, context size: " << Ctx.size() << "\n";

    namespace fs = std::filesystem;

    // 创建输出路径
    fs::path dest = out_dir.empty() ? fs::current_path() : fs::path(out_dir);
    if (!fs::exists(dest)) {
        std::error_code ec;
        fs::create_directories(dest, ec);
        if (ec) {
            llvm::errs() << "[ERROR] Cannot create output directory: " << dest.string()
                         << " (" << ec.message() << ")\n";
            return;
        }
    }
    // 遍历路由 预处理 然后生成文件
    for (auto &r : Ctx) {
        // 处理前缀
        std::string safe_prefix = r.first;
        if (!safe_prefix.empty() && safe_prefix[0] == '/')
            safe_prefix = safe_prefix.substr(1);
        for (char &c : safe_prefix)
            if (c == '/') c = '_';
        if (safe_prefix.empty())
            safe_prefix = "default";

        // 构建文件名
        std::string stem = project.empty()
            ? safe_prefix + "_routes"
            : project + "_" + safe_prefix + "_routes";
        fs::path filepath = dest / (stem + ".cpp");

        llvm::errs() << "[CODE_GEN] Creating file: " << filepath.string()
                     << ", original prefix: " << r.first << "\n";
        // 定义输出
        std::ofstream out(filepath);
        if (!out.is_open()) {
            llvm::errs() << "[ERROR] Failed to open file: " << filepath.string() << "\n";
            continue;
        }

        // 统计头文件
        std::set<std::string> set;
        for (auto v:r.second) {
            set.insert(std::visit(visitor,v[0]));
        }

        out << "#include \""<< GET_DIR(__FILE__) + "/../routes/routes.hh"<<"\"\n";
        for (auto v:set) {
            out << "#include \""<< v<<"\"\n";
        }


        // out << "/*当前的前缀是：" << r.first << ":\n";
        // llvm::errs() << "[CODE_GEN] Writing methods count: " << r.second.size() << "\n";
        //
        // for (auto v : r.second) {
        //
        //     std::string content = p_str(v);
        //     out << "\t" << content << "\n";
        //     llvm::errs() << "[CODE_GEN] Wrote: " << content << "\n";
        // }
        // out<<"*/\n\n";




    for (auto v : r.second) {
        out<<"REG_ACTION("
            << "R\"(" << std::visit(visitor,v[3]) << ")\""<<","
            << std::visit(visitor,v[1])  <<","
            << std::visit(visitor,v[2])
            <<")"<<";\n";
        }
        out.close();
        generated_files.push_back(filepath.filename().string());
        llvm::errs() << "[CODE_GEN] File closed: " << filepath.string() << "\n";
    }

    fs::path all_routes = dest / "all_routes.cpp";

    std::ofstream all(all_routes);

    if (!all.is_open()) {

        llvm::errs() << "[ERROR] Failed to open file: "

                     << all_routes.string() << "\n";

        return;

    }

    all << "// Auto generated by codegen_service. Do not edit.\n\n";

    for (const auto& file : generated_files) {

        all << "#include \"" << file << "\"\n";

    }

    all.close();

    llvm::errs() << "[CODE_GEN] Created all_routes.cpp: "

                 << all_routes.string() << "\n";

}

// ... existing code ...


// ---------------------------------------------------------------------------
// Source-file collection helpers
// ---------------------------------------------------------------------------

static const std::vector<std::string> kSourceExts = {
    ".cc", ".cpp", ".cxx", ".h", ".hh", ".hpp"
};

/// Collect all source/header files under a directory (recursive),
/// or return the single file path when given a plain file.
std::vector<std::string> collectSourceFiles(const std::string& path) {
    std::vector<std::string> files;
    namespace fs = std::filesystem;

    fs::path p(path);
    if (!fs::exists(p)) {
        llvm::errs() << "[ERROR] Path does not exist: " << path << "\n";
        return files;
    }

    if (fs::is_regular_file(p)) {
        files.push_back(p.string());
        return files;
    }

    if (fs::is_directory(p)) {
        for (auto& entry : fs::recursive_directory_iterator(p)) {
            if (!entry.is_regular_file()) continue;
            std::string ext = entry.path().extension().string();
            for (const auto& e : kSourceExts) {
                if (ext == e) {
                    files.push_back(entry.path().string());
                    break;
                }
            }
        }
        return files;
    }

    llvm::errs() << "[ERROR] Path is neither a file nor a directory: " << path << "\n";
    return files;
}

// ---------------------------------------------------------------------------

int main(int argc, const char **argv) {

    static llvm::cl::OptionCategory ToolCategory("codegen");

    // -s <path> : source file or directory
    llvm::cl::opt<std::string> InputSource(
        "s",
        llvm::cl::desc("Source file or directory to scan for C/C++ files"),
        llvm::cl::value_desc("path"),
        llvm::cl::Optional,
        llvm::cl::cat(ToolCategory)
    );

    // -d <dir>  : destination directory for generated files
    llvm::cl::opt<std::string> OutputDir(
        "d",
        llvm::cl::desc("Destination directory for generated output files (default: cwd)"),
        llvm::cl::value_desc("dir"),
        llvm::cl::Optional,
        llvm::cl::cat(ToolCategory)
    );
    std::cout<<"输出当前的输出路径："<<OutputDir<<std::endl;
    // -p <name> : project / output-file prefix
    // llvm::cl::opt<std::string> ProjectName(
    //     "p",
    //     llvm::cl::desc("Project name prepended to generated filenames"),
    //     llvm::cl::value_desc("name"),
    //     llvm::cl::Optional,
    //     llvm::cl::cat(ToolCategory)
    // );

    auto ExpectedParser =
        clang::tooling::CommonOptionsParser::create(argc, argv, ToolCategory);

    if (!ExpectedParser) {
        llvm::errs() << ExpectedParser.takeError();
        return 1;
    }

    auto &OptionsParser = ExpectedParser.get();

    // Build source-file list: -s wins over positional args
    std::vector<std::string> sourceFiles;
    if (!InputSource.empty()) {
        llvm::errs() << "[INFO] Source mode: scanning '" << InputSource.getValue() << "'\n";
        sourceFiles = collectSourceFiles(InputSource.getValue());
        if (sourceFiles.empty()) {
            llvm::errs() << "[ERROR] No source files found at: " << InputSource.getValue() << "\n";
            return 1;
        }
        llvm::errs() << "[INFO] Found " << sourceFiles.size() << " source file(s).\n";
    } else {
        sourceFiles = OptionsParser.getSourcePathList();
    }

    clang::tooling::ClangTool Tool(
        OptionsParser.getCompilations(),
        sourceFiles
    );



#ifdef __APPLE__
    std::vector<std::string> args = {
        "-std=c++20",
        "-stdlib=libc++",
        "-I/opt/homebrew/opt/llvm/include/c++/v1",
        "-isysroot",
        "/Library/Developer/CommandLineTools/SDKs/MacOSX.sdk",
        "-resource-dir",
        "/opt/homebrew/opt/llvm/lib/clang/22"
    };
#elif defined(__linux__)
    std::vector<std::string> args = {
        "-std=c++20",
        "-resource-dir",
        "/home/linuxbrew/.linuxbrew/opt/llvm/lib/clang/22"
    };
#else
    static_assert("目前不支持其他系统使用")
#endif



    Tool.appendArgumentsAdjuster(
        clang::tooling::getInsertArgumentAdjuster(
            args,
            clang::tooling::ArgumentInsertPosition::BEGIN
        )
    );


    CodeGenContext context;

    ServiceActionFactory factory(context);

    int result = Tool.run(&factory);

    code_gen(context, OutputDir.getValue());

    return 0;
}


