# (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
# SPDX-License-Identifier: Apache-2.0

import requests
from urllib3.util.retry import Retry
from requests.adapters import HTTPAdapter

class HttpClient:
    """Persistent HTTP Client (automatically reuses TCP connections)"""
    
    def __init__(self, base_url: str = "", timeout: int = 10, max_retries: int = 3):
        self.base_url = base_url.rstrip('/')
        self.timeout = timeout
        
        # Create Session (core: implements persistent connections)
        self.session = requests.Session()
        
        # Set default Keep-Alive
        self.session.headers.update({
            'Connection': 'keep-alive',
            'User-Agent': 'Python-KeepAlive-Client/1.0'
        })
        
        # Configure connection pool + auto retry (strongly recommended for production)
        retry_strategy = Retry(
            total=max_retries,
            backoff_factor=0.5,
            status_forcelist=[429, 500, 502, 503, 504],
        )
        adapter = HTTPAdapter(
            max_retries=retry_strategy,
            pool_connections=100,   # Connection pool size
            pool_maxsize=100        # Max connections
        )
        self.session.mount("http://", adapter)
        self.session.mount("https://", adapter)

    def get(self, endpoint: str, params: dict = None, **kwargs):
        """GET request"""
        url = f"{self.base_url}{endpoint}" if self.base_url else endpoint
        response = self.session.get(
            url,
            params=params,
            timeout=self.timeout,
            **kwargs
        )
        response.raise_for_status()   # Auto raise HTTP errors
        return response

    def post(self, endpoint: str, json: dict = None, data: dict = None, **kwargs):
        """POST request (supports json or form)"""
        url = f"{self.base_url}{endpoint}" if self.base_url else endpoint
        response = self.session.post(
            url,
            json=json,
            data=data,
            timeout=self.timeout,
            **kwargs
        )
        response.raise_for_status()
        return response

    def close(self):
        """Manually close connection pool (recommended to call at program end)"""
        self.session.close()


# ====================== Usage Example ======================
if __name__ == "__main__":
    # Initialize client (all requests share the same Session = persistent connection)
    client = HttpClient(base_url="http://127.0.0.1:18080", timeout=15)

    try:
        # 1. GET + query parameters
        r1 = client.get("/hello?name=ZhangSan")
        print("GET /hello:", r1.text)

        # 2. GET homepage
        r2 = client.get("/")
        print("GET /:", r2.text)

        # 3. POST request
        r3 = client.post("/echo", json={"msg": "Hello from keep-alive client"})
        print("POST /echo:", r3.text)

        # 4. Send 10 consecutive requests to observe connection reuse
        for i in range(5):
            r = client.get(f"/hello?name=test{i}")
            print(f"Request {i+1} status code:", r.status_code)

    finally:
        client.close()   # Close at program end
