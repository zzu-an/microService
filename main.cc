#include <vector>


#include "log/log_interface.hh"

struct A {
	int a;
	A(int&& t):a(t){}
	A():a(0){}

};


void func() {
	LOG_DEBUG("{}","dwadw");
}

int main() {
	func();
	return 0;
}