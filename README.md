# 🚗 Smart Campus Parking System

> **A C-powered smart parking management system with a dynamic web dashboard, intelligent slot allocation, emergency parking management, and Excel-compatible audit logging.**

Developed as a **Mini Hackathon Project at UPES Dehradun** for **Programming in C**.

---

## 📌 Project Overview

The **Smart Campus Parking System** is designed to make university parking more organized, efficient, and easier to manage.

Instead of building only a console-based C program, we developed a **dynamic web application with C as the authoritative backend**.

The system manages parking slots, vehicle entry and exit, vehicle compatibility, emergency parking, user input validation, and live parking information.

The browser acts as the user interface, while the important parking decisions are handled by the **C backend**.

---

## ✨ Key Features

- 🚗 Smart parking-slot allocation
- 🏍️ Separate 2W and 4W parking support
- 📍 Nearest compatible slot selection
- 🌐 Dynamic web-based parking dashboard
- ⚙️ C-powered backend
- 🚑 Dedicated emergency parking
- 🚪 Vehicle entry and exit management
- 🔄 Real-time dashboard refresh
- 🛡️ Server-side input validation
- 🔢 Vehicle number input limited to 10 characters
- 🚫 Duplicate vehicle detection
- 📊 Excel-compatible user activity logging
- 🧪 Boundary and edge-case testing
- 🖥️ Operator parking controls
- 🔐 Backend-controlled parking state

---

## 🏗️ System Architecture

```text
              USER / OPERATOR
                     │
                     ▼
              WEB INTERFACE
           HTML + CSS + JavaScript
                     │
                     │ HTTP / JSON
                     ▼
              C WEB SERVER
                 Mongoose
                     │
                     ▼
              PARKING ENGINE
                     │
        ┌────────────┼────────────┐
        ▼            ▼            ▼
   Slot State    Smart Slot    Validation
   Management    Allocation      Logic
        │
        ▼
 Parking Data + Excel-Compatible Audit Records
```

The **C backend remains authoritative**. The browser displays information and sends requests, but parking-slot decisions are made by the backend.

---

## 🧠 How Smart Allocation Works

When a vehicle enters:

```text
Vehicle Number + Type
          ↓
Validate Input
          ↓
Check Duplicate Vehicle
          ↓
Search Compatible Slots
          ↓
Calculate Distance
          ↓
Select Nearest Available Slot
          ↓
Mark Slot OCCUPIED
          ↓
Update Web Dashboard
```

When the vehicle exits, its slot becomes **AVAILABLE** again.

---

## 🚦 Parking States

The system supports multiple parking states:

- `AVAILABLE`
- `OCCUPIED`
- `RESERVED`
- `BOOKING_HOLD`
- `EMERGENCY_RESERVED`
- `OUT_OF_SERVICE`

These states help prevent invalid parking operations and provide a structured parking-management model.

---

## 📊 Excel-Compatible Audit Logging

User-generated parking activity is recorded in an **Excel-compatible data file**.

This provides:

- Activity history
- Human-readable records
- Easier inspection by administrators
- Accountability
- Security auditing
- Data that can later be analyzed using Excel

Operator/system activity can be separated from normal user-generated records where required.

---

## 💻 Technologies Used

| Technology | Purpose |
|---|---|
| **C** | Core backend and parking logic |
| **Mongoose** | Embedded C HTTP server |
| **HTML** | Web interface structure |
| **CSS** | Dashboard design |
| **JavaScript** | Dynamic frontend/API communication |
| **CSV / Excel-compatible data** | User activity records |
| **GCC** | C compilation |
| **Git & GitHub** | Version control and project hosting |

---

## 📂 Project Structure

```text
Parking_Guide/
│
├── src/          # C source files
├── include/      # C header files
├── web/          # HTML, CSS and JavaScript
├── tests/        # Automated C tests
├── database/     # User/audit records
├── docs/         # Project documentation
├── lib/          # Mongoose C web-server library
│
├── Makefile
├── build.bat
├── run.bat
└── parking_server.exe
```

---

## ▶️ How to Run

### Windows

Build the project:

```bat
.\build.bat
```

Run the server:

```bat
.\run.bat
```

Or:

```bat
.\parking_server.exe 8080
```

Keep the terminal open.

Then open:

```text
http://127.0.0.1:8080
```

in your browser.

---

## 👥 Team Members

### Krishna Khandelwal
**SAP ID:** 590033474

### Aditya Uniyal
**SAP ID:** 590038882

### Pranav Sapra
**SAP ID:** 590036949

---

## 🎓 Academic Information

**University:** UPES Dehradun  
**Department:** Computer Science & Engineering  
**Course:** Programming in C  
**Project:** Mini Hackathon – Smart Campus Parking System  
**Faculty Mentor:** Prof. Mohd. Suhaib Kanroo

---

## 🔮 Future Scope

The system can be extended with:

- 📷 Automatic Number Plate Recognition (ANPR)
- 📡 IoT parking sensors
- 🚧 Automated entry/exit barriers
- 🔐 Stronger authentication and access control
- 💾 Advanced persistent storage
- ⚡ Event-driven live updates
- 🗺️ Campus parking navigation
- 📱 Mobile/PWA interface
- 📈 Parking usage analytics

---

## 🎯 Project Goal

Our objective was not simply to create another C console program.

We wanted to demonstrate how fundamental C programming concepts can be combined with web technologies to create a **practical, dynamic, real-world application**.

This project helped us apply:

`Structures` • `Arrays` • `Strings` • `Functions` • `File Handling` • `State Management` • `Algorithms` • `Validation` • `HTTP Communication`

---

## 🙏 Acknowledgement

We sincerely thank **Prof. Mohd. Suhaib Kanroo** for his guidance and support throughout the development of this project.

We also thank **UPES Dehradun** for providing us the opportunity to explore practical applications of C programming through the Mini Hackathon.

---

### ⭐ Smart Campus Parking System

**Built with C. Designed for smarter campus mobility.**
