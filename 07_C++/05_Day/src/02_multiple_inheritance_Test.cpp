#include <iostream>
#include <string>
#include <vector>

class Payment {
public:
    void processPayment(double amount, std::string paymentStatus, std::string transactionId);
    void getPaymentInfo() const;

private:
    double amount;
    std::string paymentStatus;
    std::string transactionId;
};

void Payment::processPayment(double amount, std::string paymentStatus, std::string transactionId){
    this->amount = amount;
    this->paymentStatus = paymentStatus;
    this->transactionId = transactionId;
}  

void Payment::getPaymentInfo() const {}

class Order {
public:
    bool createOrder();
    std::string updateOrderStatus();
    std::string getOrderInfo() const;

protected:
    std::string orderId;
    std::string orderStatus;
    std::vector<std::string>items;
    
};

class OnlineOrder : public Payment, public Order {
public:
    
    void conpleteTransaction();
    void showDetails();

private:
    // 在线交易平台 web , app ...
    std::string platform;
};

int main(void) {

    return 0;
}
