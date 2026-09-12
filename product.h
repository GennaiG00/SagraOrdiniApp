#ifndef PRODUCT_H
#define PRODUCT_H

#include <QString>
#include <QMap>
#include <QList>

struct Product {
    QString name;
    double price;
    QString area;
    QMap<QString, int> meat;
};

struct Order {
    int number;
    QString state = "new";
    QList<Product> products;
};

#endif // PRODUCT_H