#pragma once

#include <functional>

using Subscriber = std::function<int(int, int, int)>;
void subscribe(Subscriber subscriber);
