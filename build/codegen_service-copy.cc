// #include <clang/Frontend/FrontendActions.h>
// #include <clang/Tooling/CommonOptionsParser.h>
// #include <clang/Tooling/Tooling.h>
// #include <clang/AST/AST.h>
// #include <clang/AST/RecursiveASTVisitor.h>
// #include <fstream>
// #include <iostream>
// #include <ostream>
// #include <coroutine>
// using namespace clang;
//
// using service_type = std::unordered_map<std::string,std::string>;
// using any_variant = std::variant<
//     int,
//     std::string,
//     bool,
//     std::unordered_map<std::string,std::string>
// >;
// using param_type = std::vector<any_variant>;
// using action_type = std::unordered_map<std::string,param_type>;
// static std::vector<std::string> v;
//
// std::string p_str(std::string func,std::string attr) {
//     std::cout<<"当前函数是："<<func<<",其属性是："<<attr;
//     return "当前函数是："+ func+",其属性是："+attr;
// }
//
// /*
//  * 1 不允许多个AtomBase
//  * 2 不允许循环继承
//  */
// class ServiceVisitor : public RecursiveASTVisitor<ServiceVisitor> {
//
// public:
//
//     std::string getBaseName(const clang::CXXBaseSpecifier &base) {
//         const clang::Type* t = base.getType().getCanonicalType().getTypePtr();
//
//         if (const auto* spec = llvm::dyn_cast<const clang::TemplateSpecializationType>(t)) {
//             if (auto* tmpl = spec->getTemplateName().getAsTemplateDecl()) {
//                 return tmpl->getNameAsString();
//             }
//         } else if (const auto* record = t->getAs<clang::RecordType>()) {
//             if (auto* decl = llvm::dyn_cast<clang::CXXRecordDecl>(record->getDecl())) {
//                 return decl->getNameAsString();
//             }
//         }
//         return "";
//     }
//
//     bool isDerivedFromAtomBase(const CXXRecordDecl* decl) {
//         if (!decl || !decl->hasDefinition() || !decl->isCompleteDefinition()) return false;
//
//         for (auto &base : decl->bases()) {
//             if (getBaseName(base)=="AtomBase")return true;
//
//             QualType baseType = base.getType();
//             if (baseType.isNull()) continue;
//             const Type* unwrappedType = baseType.getCanonicalType().getTypePtr();
//             if (!unwrappedType)continue;
//             // 递归检查基类
//             // if (const auto* baseRecord = dyn_cast<CXXRecordDecl>(unwrappedType->getAsCXXRecordDecl())) {
//             if (const CXXRecordDecl* baseRecord = unwrappedType->getAsCXXRecordDecl()) {
//                 if (isDerivedFromAtomBase(baseRecord)) {
//                     return true;
//                 }
//             }
//         }
//
//         return false;
//     }
//
//
//     bool VisitCXXRecordDecl(CXXRecordDecl* cls) {
//     // --- [Log 0] 入口检查 ---
//     llvm::errs()<<"开始visit\n";
//
//     if (!cls) {
//         llvm::errs() << "[DEBUG] VisitCXXRecordDecl: Received NULL class pointer!\n";
//         return true;
//     }
//
//
//
//     if (!cls->hasDefinition()) {
//         // 只有声明没有定义的类（通常是前向声明），跳过
//         // llvm::errs() << "[DEBUG] Skip forward declaration: " << cls->getNameAsString() << "\n";
//         return true;
//     }
//
//     std::string className = cls->getNameAsString();
//     llvm::errs() << "\n[DEBUG] ==========================================\n";
//     llvm::errs() << "[DEBUG] Processing Class: " << className << "\n";
//     llvm::errs() << "[DEBUG] IsCompleteDefinition: " << (cls->isCompleteDefinition() ? "Yes" : "No") << "\n";
//
//     // -------------------------
//     // 1. 判断继承 AtomBase
//     // -------------------------
//     bool is_atom = false;
//     llvm::errs() << "[DEBUG] Checking bases for '" << className << "' (Count: " << cls->getNumBases() << ")...\n";
//
//     // for (const auto &baseSpecifier : cls->bases()) {
//     //     QualType baseQualType = baseSpecifier.getType();
//     //
//     //     // [Log 1.1] 检查 QualType 是否为空
//     //     if (baseQualType.isNull()) {
//     //         llvm::errs() << "  -> [WARN] Base type is NULL (Dependency unresolved?). Skipping.\n";
//     //         continue;
//     //     }
//     //
//     //     const Type* baseTypePtr = baseQualType.getTypePtr();
//     //     // [Log 1.2] 检查 Type 指针是否为空 (这是之前崩溃的高发区)
//     //     if (!baseTypePtr) {
//     //         llvm::errs() << "  -> [WARN] Base TypePtr is NULL (DependentType?). Skipping.\n";
//     //         continue;
//     //     }
//     //
//     //     // 获取未限定的类型字符串
//     //     QualType unqualifiedType = baseQualType.getUnqualifiedType();
//     //     std::string base_name = unqualifiedType.getAsString();
//     //
//     //     llvm::errs() << "  -> [INFO] Found Base: '" << base_name << "'\n";
//     //
//     //     if (base_name.find("AtomBase") != std::string::npos) {
//     //         llvm::errs() << "  -> [MATCH] Found AtomBase inheritance!\n";
//     //         is_atom = true;
//     //         break;
//     //     }
//     // }
//     is_atom = isDerivedFromAtomBase(cls);
//         // cls->dumpColor();
//         // std::cout<< "++++++++++++++++++++++++" <<std::endl;
//     if (!is_atom) {
//         llvm::errs() << "[DEBUG] Class '" << className << "' does NOT inherit from AtomBase. Skipping.\n";
//         return true;
//     }
//     llvm::errs() << "[DEBUG] Class '" << className << "' IS an AtomBase subclass.\n";
//
//     // -------------------------
//     // 2. 获取 __prefix
//     // -------------------------
//     std::string prefix;
//     llvm::errs() << "[DEBUG] Scanning fields for '__prefix'...\n";
//
//     // 注意：fields() 返回的是 FieldDecl* 迭代器范围
//     for (auto field : cls->fields()) {
//         if (!field) continue;
//         std::string fieldName = field->getNameAsString();
//
//         if (fieldName != "__prefix") {
//             // llvm::errs() << "  -> Skip field: " << fieldName << "\n";
//             continue;
//         }
//
//         llvm::errs() << "  -> [FOUND] Field '__prefix' found.\n";
//
//         auto init = field->getInClassInitializer();
//         if (!init) {
//             llvm::errs() << "  -> [WARN] Field '__prefix' has no in-class initializer.\n";
//             continue;
//         }
//
//         // 忽略隐式转换节点，直达核心表达式
//         Expr* cleanInit = init->IgnoreImplicit();
//         llvm::errs() << "  -> [INFO] Initializer Type: " << cleanInit->getStmtClassName() << "\n";
//
//         // 情况 A: 直接字符串字面量 "abc"
//         if (auto str = llvm::dyn_cast<StringLiteral>(cleanInit)) {
//             prefix = str->getString().str();
//             llvm::errs() << "  -> [SUCCESS] Extracted prefix (StringLiteral): '" << prefix << "'\n";
//         }
//         // 情况 B: 构造函数调用 std::string("abc")
//         else if (auto construct = llvm::dyn_cast<CXXConstructExpr>(cleanInit)) {
//             llvm::errs() << "  -> [INFO] Found CXXConstructExpr, checking args (Count: " << construct->getNumArgs() << ")...\n";
//             for (const auto* arg : construct->arguments()) {
//                 if (!arg) continue;
//                 const Expr* cleanArg = arg->IgnoreImplicit();
//
//                 if (auto str = llvm::dyn_cast<StringLiteral>(cleanArg)) {
//                     prefix = str->getString().str();
//                     llvm::errs() << "  -> [SUCCESS] Extracted prefix (from CXXConstructExpr arg): '" << prefix << "'\n";
//                     break;
//                 } else {
//                     llvm::errs() << "     -> Arg Type: " << cleanArg->getStmtClassName() << " (Not StringLiteral)\n";
//                 }
//             }
//         } else {
//             llvm::errs() << "  -> [WARN] Unknown initializer type for __prefix: " << cleanInit->getStmtClassName() << "\n";
//         }
//     }
//
//     if (prefix.empty()) {
//         llvm::errs() << "[DEBUG] Class '" << className << "' has empty prefix. Skipping.\n";
//         return true;
//     }
//     llvm::errs() << "[DEBUG] Final Prefix for '" << className << "': '" << prefix << "'\n";
//
//     // -------------------------
//     // 3. 遍历类方法
//     // -------------------------
//     llvm::errs() << "[DEBUG] Scanning methods for '" << className << "'...\n";
//
//     for (auto method : cls->methods()) {
//         if (!method) continue;
//
//         std::string methodName = method->getNameAsString();
//         bool isImplicit = method->isImplicit();
//         bool hasBody = method->hasBody();
//         bool isPureVirtual = method->isPureVirtual();
//         bool isUserProvided = method->isUserProvided();
//
//         // [Log 3.1] 方法基本信息
//         llvm::errs() << "  -> [METHOD] " << methodName
//                      << " (Implicit:" << (isImplicit ? "Y" : "N")
//                      << ", HasBody:" << (hasBody ? "Y" : "N")
//                      << ", PureVirtual:" << (isPureVirtual ? "Y" : "N")
//                      << ", UserProvided:" << (isUserProvided ? "Y" : "N")
//                      << ")\n";
//
//         // 过滤策略：
//         // 1. 如果是隐式的（编译器生成的默认构造/析构等），通常不需要处理，除非你有特殊需求
//         if (isImplicit) {
//             llvm::errs() << "     -> [SKIP] Ignoring implicit method.\n";
//             continue;
//         }
//
//         // 2. 如果没有函数体且不是纯虚函数，说明只是声明，无法获取详细逻辑（视需求而定，这里选择跳过）
//         if (!isUserProvided && !isPureVirtual) { //  !hasBody &&
//             llvm::errs() << "     -> [SKIP] No body and not pure virtual.\n";
//             continue;
//         }
//
//         // 3. 查找 REG 注解
//         std::string route;
//         bool hasAnnotate = false;
//
//         for (auto attr : method->attrs()) {
//             if (!attr) continue;
//             if (auto ann = llvm::dyn_cast<AnnotateAttr>(attr)) {
//                 route = ann->getAnnotation().str();
//                 hasAnnotate = true;
//                 llvm::errs() << "     -> [ANNOTATION] Found: '" << route << "'\n";
//             } else {
//                 // llvm::errs() << "     -> Attr Type: " << attr->getAttrName() << "\n";
//             }
//         }
//
//         if (!hasAnnotate || route.empty()) {
//             llvm::errs() << "     -> [SKIP] No valid REG annotation found.\n";
//             continue;
//         }
//
//         // 4. 收集成功信息
//         llvm::errs() << "     -> [MATCH] >>> " << className << "::" << methodName
//                      << " | prefix=" << prefix << " route=" << route << "\n";
//
//         // 调用你的原始输出函数
//             v.push_back(p_str(className + "::" + methodName, "prefix=" + prefix + " route=" + route));
//
//         }
//
//         llvm::errs() << "[DEBUG] Finished processing Class: " << className << "\n";
//         return true;
//     }
//
// };
//
//
//
//
//
// bool isHeaderFile(const ASTContext& Context) {
//     const auto& sm = Context.getSourceManager();
//     const auto& mainFileId = sm.getMainFileID();
//
//     SourceLocation loc = sm.getLocForStartOfFile(mainFileId);
//     std::string filename = sm.getFilename(loc).str();
//
//     return filename.find(".h") != std::string::npos ||
//            filename.find(".hpp") != std::string::npos;
// }
// class ServiceConsumer:public ASTConsumer {
// public:
//
//     void HandleTranslationUnit(ASTContext &Ctx) override {
//
//         // 只处理头文件
//         // if (!isHeaderFile(Ctx))return;
//
//
//         ServiceVisitor visitor;
//         visitor.TraverseDecl(Ctx.getTranslationUnitDecl());
//     };
//
// };
//
// class ServiceAction:public ASTFrontendAction {
// public:
//
//     std::unique_ptr<ASTConsumer>
//     CreateASTConsumer(CompilerInstance&,StringRef)override {
//         return std::make_unique<ServiceConsumer>();
//     }
//
//     // void EndSourceFileAction() override {
//     //     std::ofstream out("");
//     // };
//
//
// };
//
//
// int main(int argc, const char **argv) {
//
//     static llvm::cl::OptionCategory ToolCategory("codegen");
//
//     auto ExpectedParser =
//         clang::tooling::CommonOptionsParser::create(argc, argv, ToolCategory);
//
//     if (!ExpectedParser) {
//         llvm::errs() << ExpectedParser.takeError();
//         return 1;
//     }
//
//     auto &OptionsParser = ExpectedParser.get();
//
//     clang::tooling::ClangTool Tool(
//         OptionsParser.getCompilations(),
//         OptionsParser.getSourcePathList()
//     );
//
//
//
// #ifdef __APPLE__
//     std::vector<std::string> args = {
//         "-std=c++20",
//         "-stdlib=libc++",
//         "-I/opt/homebrew/opt/llvm/include/c++/v1",
//         "-isysroot",
//         "/Library/Developer/CommandLineTools/SDKs/MacOSX.sdk",
//         "-resource-dir",
//         "/opt/homebrew/opt/llvm/lib/clang/22"
//     };
// #elif defined(__linux__)
//     std::vector<std::string> args = {
//         "-std=c++20",
//         "-resource-dir",
//         "/home/linuxbrew/.linuxbrew/opt/llvm/lib/clang/22"
//     };
// #else
//     static_assert("目前不支持其他系统使用")
// #endif
//
//
//
//     Tool.appendArgumentsAdjuster(
//         clang::tooling::getInsertArgumentAdjuster(
//             args,
//             clang::tooling::ArgumentInsertPosition::BEGIN
//         )
//     );
//
//
//     Tool.run(
//         clang::tooling::newFrontendActionFactory<ServiceAction>().get()
//     );
//     llvm::errs() << "[MAIN] After Tool.run(), vector v size: " << v.size() << "\n";
//     std::cout<<"开始..." <<v.size()<<std::endl;
//     int id = 0;
//     for (auto i:v) {
//         std::cout<< "[" << ++id <<"]: "<<i<<std::endl;
//     }
//
//     return 0;
// }



#include <clang/AST/AST.h>
#include <clang/AST/RecursiveASTVisitor.h>
#include <clang/Frontend/FrontendActions.h>
#include <clang/Tooling/CommonOptionsParser.h>
#include <clang/Tooling/Tooling.h>

#include <fstream>
#include <vector>
#include <string>

using namespace clang;
using namespace clang::tooling;

struct RouteInfo {
    std::string cls;
    std::string method;
    std::string route;
};
struct CodegenContext {
    std::vector<RouteInfo> routes;
    int count = 0;
};

class ServiceVisitor : public RecursiveASTVisitor<ServiceVisitor> {
public:
    explicit ServiceVisitor(ASTContext *ctx,
                            std::vector<RouteInfo> &routes)
        : ctx(ctx), routes(routes) {}

    bool VisitCXXMethodDecl(CXXMethodDecl *method) {

        if (!method->getParent())
            return true;
        SourceManager &sm = ctx->getSourceManager();

        // 只处理当前 .cc 文件里的代码
        if (!sm.isInMainFile(method->getLocation()))
            return true;


        std::string cls = method->getParent()->getNameAsString();
        std::string name = method->getNameAsString();

        for (auto *attr : method->attrs()) {
            if (auto *ann = dyn_cast<AnnotateAttr>(attr)) {

                RouteInfo info;
                info.cls = cls;
                info.method = name;
                info.route = ann->getAnnotation().str();

                routes.push_back(info);
            }
        }

        return true;
    }

private:
    ASTContext *ctx;
    std::vector<RouteInfo> &routes;
};

class ServiceConsumer : public ASTConsumer {
public:
    explicit ServiceConsumer(ASTContext *ctx,
                             std::vector<RouteInfo> &routes)
        : visitor(ctx, routes) {}

    void HandleTranslationUnit(ASTContext &ctx) override {
        visitor.TraverseDecl(ctx.getTranslationUnitDecl());
    }

private:
    ServiceVisitor visitor;
};

class ServiceAction : public ASTFrontendAction {
public:

    ServiceAction(CodegenContext &context):routes(context.routes),count(context.count) {

    }


    std::vector<RouteInfo>& routes;
    int& count;
    std::unique_ptr<ASTConsumer>
    CreateASTConsumer(CompilerInstance &CI,
                      StringRef file) override {

        return std::make_unique<ServiceConsumer>(
            &CI.getASTContext(),
            routes
        );
    }

    void EndSourceFileAction() override {
        // 每个文件结束时打印
        llvm::errs() << "Parsed file: "
                     << getCurrentFile().str()
                     << "\n";
    }

    void EndSourceFile() override{

        std::ofstream out(std::to_string(count++) + "_routes.gen.cpp");

        out << "#include <unordered_map>\n";
        out << "#include <string>\n\n"<<getCurrentFile().str();

        out << "std::unordered_map<std::string,std::string> ROUTES = {\n";

        for (auto &r : routes) {
            out << " {\""
                << r.route
                << "\", \""
                << r.cls << "::"
                << r.method
                << "\"},\n";
        }

        out << "};\n";
    }
};


class ServiceActionFactory : public FrontendActionFactory {
public:
    ServiceActionFactory(CodegenContext& context)
        : context(context) {}

    std::unique_ptr<FrontendAction> create() override {
        return std::make_unique<ServiceAction>(context);
    }

private:
    CodegenContext& context;
};

int main(int argc, const char **argv) {

    static llvm::cl::OptionCategory ToolCategory("codegen");

    auto ExpectedParser =
        CommonOptionsParser::create(argc, argv, ToolCategory);

    if (!ExpectedParser) {
        llvm::errs() << ExpectedParser.takeError();
        return 1;
    }

    auto &OptionsParser = ExpectedParser.get();

    ClangTool Tool(
        OptionsParser.getCompilations(),
        OptionsParser.getSourcePathList()
    );

        std::vector<std::string> args = {
            "-std=c++20",
            "-resource-dir",
            "/home/linuxbrew/.linuxbrew/opt/llvm/lib/clang/22"
        };


        Tool.appendArgumentsAdjuster(
            clang::tooling::getInsertArgumentAdjuster(
                args,
                clang::tooling::ArgumentInsertPosition::BEGIN
            )
        );

    for (auto src:OptionsParser.getSourcePathList()) {

    }

    CodegenContext context;

    ServiceActionFactory factory(context);

    int result = Tool.run(&factory);

    llvm::errs() << "Tool finished\n";

    return result;
}