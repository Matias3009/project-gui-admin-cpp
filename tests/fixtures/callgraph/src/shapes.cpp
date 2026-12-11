// shapes.cpp -- a virtual call: total() reaches Square::area through Shape.
namespace geo {

struct Shape {
    virtual ~Shape() = default;
    virtual double area() const = 0;
};

struct Square : Shape {
    double side = 1;
    double area() const override { return side * side; }
};

double total(const Shape& s) { return s.area(); }

} // namespace geo
