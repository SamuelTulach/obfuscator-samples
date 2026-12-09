#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <typeinfo>

constexpr double PI = 3.14159265358979323846;
constexpr int SHAPE_COUNT = 6;

class Shape
{
public:
    explicit Shape(uint32_t id) : id_(id) { ++live; }
    virtual ~Shape() { --live; ++destroyed; }

    virtual double area() const = 0;
    virtual double perimeter() const = 0;
    virtual const char* kind() const { return "shape"; }

    uint32_t id() const { return id_; }

    static int live;
    static int destroyed;

private:
    uint32_t id_;
};

int Shape::live = 0;
int Shape::destroyed = 0;

class Circle : public Shape
{
public:
    Circle(uint32_t id, double radius) : Shape(id), radius_(radius) {}
    double area() const override { return PI * radius_ * radius_; }
    double perimeter() const override { return 2.0 * PI * radius_; }
    const char* kind() const override { return "circle"; }

private:
    double radius_;
};

class Rectangle : public Shape
{
public:
    Rectangle(uint32_t id, double width, double height) : Shape(id), width_(width), height_(height) {}
    double area() const override { return width_ * height_; }
    double perimeter() const override { return 2.0 * (width_ + height_); }
    const char* kind() const override { return "rectangle"; }

protected:
    double width_;
    double height_;
};

class Square final : public Rectangle
{
public:
    Square(uint32_t id, double side) : Rectangle(id, side, side) {}
    const char* kind() const override { return "square"; }
};

class Triangle : public Shape
{
public:
    Triangle(uint32_t id, double a, double b, double c) : Shape(id), a_(a), b_(b), c_(c) {}

    double area() const override
    {
        double s = (a_ + b_ + c_) / 2.0;
        return std::sqrt(s * (s - a_) * (s - b_) * (s - c_));
    }

    double perimeter() const override { return a_ + b_ + c_; }

private:
    double a_;
    double b_;
    double c_;
};

class Named
{
public:
    virtual ~Named() = default;
    virtual const char* name() const = 0;
};

class Scalable
{
public:
    virtual ~Scalable() = default;
    virtual void scale(double factor) = 0;
};

class Label : public Shape, public Named, public Scalable
{
public:
    Label(uint32_t id, const char* text) : Shape(id), text_(text), size_(1.0) {}
    double area() const override { return static_cast<double>(std::strlen(text_)) * size_ * size_; }
    double perimeter() const override { return 2.0 * (static_cast<double>(std::strlen(text_)) + 1.0) * size_; }
    const char* kind() const override { return "label"; }
    const char* name() const override { return text_; }
    void scale(double factor) override { size_ *= factor; }

private:
    const char* text_;
    double size_;
};

struct Base
{
    virtual ~Base() = default;
    virtual int value() const { return base_data; }
    int base_data = 10;
};

struct Left : virtual Base
{
    int value() const override { return base_data + 2; }
};

struct Right : virtual Base
{
    virtual int extra() const { return base_data * 5; }
};

struct Diamond final : Left, Right
{
    int value() const override { return Left::value() * 3; }
    int extra() const override { return Right::extra() + 1; }
};

__declspec(noinline) Shape* make_shape(uint32_t id, uint32_t seed)
{
    uint32_t kind = (seed + id) % 5;
    double size = static_cast<double>(1 + ((seed >> id) & 7));

    switch (kind)
    {
    case 0: return new Circle(id, size);
    case 1: return new Rectangle(id, size, size + 2.0);
    case 2: return new Square(id, size);
    case 3: return new Triangle(id, size + 2.0, size + 3.0, size + 4.0);
    default: return new Label(id, "landscape");
    }
}

static void print_shape(const Shape* shape)
{
    std::printf("  #%u %s (%s) area %.4f perimeter %.4f\n",
                shape->id(), shape->kind(), typeid(*shape).name(), shape->area(), shape->perimeter());
}

int main(int argc, char** argv)
{
    char* end = nullptr;
    unsigned long long value = argc == 2 ? std::strtoull(argv[1], &end, 0) : 0;
    if (argc != 2 || end == argv[1] || *end != '\0' || value > 0xFFFFFFFFull)
    {
        std::printf("usage: 16-cpp_classes <seed>\n");
        std::printf("  seed: 32-bit unsigned number, decimal or 0x-prefixed hex\n");
        return 1;
    }
    uint32_t seed = static_cast<uint32_t>(value);

    Shape* shapes[SHAPE_COUNT];
    for (int i = 0; i < SHAPE_COUNT; i++)
        shapes[i] = make_shape(static_cast<uint32_t>(i), seed);

    std::printf("shapes:\n");
    for (int i = 0; i < SHAPE_COUNT; i++)
        print_shape(shapes[i]);

    int rectangles = 0;
    int named = 0;
    double total_area = 0.0;
    for (int i = 0; i < SHAPE_COUNT; i++)
    {
        if (dynamic_cast<Rectangle*>(shapes[i]) != nullptr)
            rectangles++;

        if (Named* n = dynamic_cast<Named*>(shapes[i]))
        {
            named++;
            if (Scalable* s = dynamic_cast<Scalable*>(n))
                s->scale(2.0);
        }
        total_area += shapes[i]->area();
    }

    std::printf("rectangles (dynamic_cast): %d\n", rectangles);
    std::printf("named (cross cast):        %d\n", named);
    std::printf("total area after scale:    %.4f\n", total_area);

    Diamond diamond;
    Base* base = &diamond;
    Right* right = dynamic_cast<Right*>(base);
    std::printf("diamond: value %d, extra %d, type %s\n",
                base->value(), right != nullptr ? right->extra() : -1, typeid(*base).name());

    std::printf("live before delete: %d", Shape::live);
    for (int i = 0; i < SHAPE_COUNT; i++)
        delete shapes[i];
    std::printf(", after: %d, destroyed: %d\n", Shape::live, Shape::destroyed);

    return 0;
}
