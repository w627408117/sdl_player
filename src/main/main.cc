#include <cstdlib>
#include "singleton/Singleton.h"
#include <iostream>


class A: public wyan::base::NonCopyable {
    public:
        A() = default;
        ~A() = default;

        void Print()
        {
            std::cout << "This is A!!!" << std::endl;
        }
};


#define sA wyan::base::Singleton<A>::Instance()

int main()
{
    sA->Print();
    return EXIT_SUCCESS;
}