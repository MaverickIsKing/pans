__attribute__((noinline)) int add(int a, int b)
{
    return a + b;
}

__attribute__((noinline)) int addTenMore(int c, int d)
{
    int a = c + d;
    return add(a, 10);
}

int main([[maybe_unused]]int argc, [[maybe_unused]]char* argv[])
{
    int a = 1;
    int b = 2;
    int c = 3;
    return addTenMore(a, b) + c;
}
