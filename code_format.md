```c++
namespace my_space::user {

#define MAX_RRR 10

class MyClass{ // 名词开头


    void startCompute(int user_id){ // 动词开头

    }
    
    void is_empty(){
    }    

private:
    int _userId;
    int _user_name;
};

}

```
- NOTE:说明（比如这个函数的实现复杂度）
- BUG:已知缺陷，需要修复
- FIXME:不平常实现手段 需要修复/重构
- REVIEW:需要审查 逻辑漏洞
- TODO:需要去做的功能或任务（这个比FIXME更大）

```c++

// NOTE:当前是演示，展示不同提示词的使用；当前函数时间复杂度O(1)
// TODO:当前函数需要实现上传头像功能（这个是怎么功能模块）
// FIXME:当前实现有点问题 没有解决 扩容 可能导致的问题；临时性解决方案 需要处理
// BUG: 目前已经出现偶发性空指针异常
// REVIEW:当前代码涉及并发 需要 审视 
void Func(){
}

```



