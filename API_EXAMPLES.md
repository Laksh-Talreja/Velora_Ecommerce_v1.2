# API quick examples (curl). Success `{"ok":true,"data":...}`, error `{"ok":false,"error":{code,message,field,details}}`.
```
curl localhost:8080/api/products?sort=price_asc&minPrice=5000&maxPrice=20000
curl -H "X-Session-Id: s_0123456789abcdef" -H "Content-Type: application/json" -d '{"productId":"p001","variantId":"p001-M","quantity":1}' localhost:8080/api/cart/add
curl -H "Content-Type: application/json" -d '{"email":"ayesha@example.com","password":"velora123"}' localhost:8080/api/auth/login      # -> challengeId (the code is e-mailed; with mail_mode=console it is printed in the server window)
curl -H "Content-Type: application/json" -d '{"challengeId":"...","code":"123456"}' localhost:8080/api/auth/otp/verify                # -> token
curl -H "Authorization: Bearer <token>" localhost:8080/api/orders
curl -H "Content-Type: application/json" -d '{"username":"owner1","password":"..."}' localhost:8080/api/admin/login
curl -H "Authorization: Bearer <adminToken>" "localhost:8080/api/admin/dsa/insight?section=queue"
```
All routes are listed in `src/api/api_routes.cpp` and follow Integration Contract v1.1.
